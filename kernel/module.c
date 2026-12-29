#include <stddef.h>
#include <stdint.h>
#include "arch/x86_64/cpu.h"
#include "kernel/multiboot2.h"
#include "kernel/module.h"
#include "kernel/pmm.h"
#include "lib/stdio.h"
#include "lib/string.h"
#include "arch/x86_64/memlayout.h"
#include "arch/x86_64/paging.h"
#include "arch/x86_64/gdt.h"
#include "kernel/elf.h"
#include "kernel/ramdisk.h"
#include "arch/x86_64/usermode.h"
#include "kernel/syscall.h"

static uint8_t um_kstacks[UM_MAX_DEPTH][UM_KSTACK_SIZE] __attribute__((aligned(16)));

typedef void (*module_entry_fn)(void);

const struct mb2_tag_module *find_module(const char *name) {
	const size_t cmdline_offset = offsetof(struct mb2_tag_module, cmdline);
	const size_t name_len = strlen(name);

	for (const struct mb2_tag *tag = mb2_find_tag_from(NULL, MB2_TAG_MODULE);
		 tag != NULL;
		 tag = mb2_find_tag_from(tag, MB2_TAG_MODULE)) {
		if (tag->size <= cmdline_offset) {
			continue;
		}

		const struct mb2_tag_module *mod = (const struct mb2_tag_module *)tag;
		size_t cmdline_bytes = tag->size - cmdline_offset;
		/* Require a complete NUL-terminated exact match. */
		if (cmdline_bytes <= name_len) {
			continue;
		}
		if (strncmp(mod->cmdline, name, name_len) == 0 &&
			mod->cmdline[name_len] == '\0') {
			return mod;
		}
	}
	return NULL;
}

static void free_mapped_pages(size_t pages) {
	uint64_t pml4 = paging_kernel_pml4();
	for (size_t i = 0; i < pages; i++) {
		uint64_t frame = unmap_page(pml4, MODULE_EXEC_BASE + i * FRAME_SIZE);
		if (frame != 0) {
			pmm_free_frame(frame);
		}
	}
}
static int map_user_stack(uint64_t pml4, uint64_t frames[USER_STACK_PAGES]) {
	for (size_t i = 0; i < USER_STACK_PAGES; i++) {
		uint64_t frame = pmm_alloc_frame();
		if (frame == 0) {
			return -1;
		}
		frames[USER_STACK_PAGES - 1 - i] = frame;
		memset((void *)PHYS_TO_VIRT(frame), 0, FRAME_SIZE);
		uint64_t virt = USER_TOP - (i + 1) * FRAME_SIZE;
		if (map_page(pml4, virt, frame, PTE_USER | PTE_WRITABLE | PTE_NX) != 0) {
			pmm_free_frame(frame);
			return -1;
		}
	}
	return 0;
}

static uint64_t user_stack_base(void) {
	return USER_TOP - (uint64_t)USER_STACK_PAGES * FRAME_SIZE;
}

static int user_stack_write(uint64_t frames[USER_STACK_PAGES], uint64_t vaddr, const void *src, size_t len) {
	uint64_t base = user_stack_base();
	if (vaddr < base || len > USER_TOP - vaddr) {
		return -1;
	}
	const uint8_t *s = (const uint8_t *)src;
	while (len > 0) {
		uint64_t offset = vaddr - base;
		uint64_t page = offset / FRAME_SIZE;
		uint64_t page_off = offset % FRAME_SIZE;
		size_t chunk = FRAME_SIZE - page_off;
		if (chunk > len) {
			chunk = len;
		}
		memcpy((uint8_t *)PHYS_TO_VIRT(frames[page]) + page_off, s, chunk);
		vaddr += chunk;
		s += chunk;
		len -= chunk;
	}
	return 0;
}

static int build_user_stack(uint64_t frames[USER_STACK_PAGES], int argc, const char *const argv[], uint64_t *rsp_out) {
	uint64_t stack_base = user_stack_base();
	uint64_t sp = USER_TOP - 16;
	uint64_t arg_addrs[ARG_MAX];

	for (int i = 0; i < argc; i++) {
		const char *s = argv[i] != NULL ? argv[i] : "";
		size_t len = strlen(s) + 1;
		if (len > ARG_LEN_MAX || sp < stack_base + len) {
			return -1;
		}
		sp -= len;
		if (user_stack_write(frames, sp, s, len) != 0) {
			return -1;
		}
		arg_addrs[i] = sp;
	}

	sp &= ~0xFULL;
	uint64_t used = (uint64_t)(argc + 3) * sizeof(uint64_t);
	if (sp < stack_base + used) {
		return -1;
	}
	sp -= used;
	sp &= ~0xFULL;
	if (sp < stack_base || used > USER_TOP - sp) {
		return -1;
	}

	uint64_t p = sp;
	uint64_t zero = 0;
	uint64_t count = (uint64_t)argc;
	user_stack_write(frames, p, &count, sizeof(count));
	p += 8;
	for (int i = 0; i < argc; i++) {
		user_stack_write(frames, p, &arg_addrs[i], sizeof(arg_addrs[i]));
		p += 8;
	}
	user_stack_write(frames, p, &zero, sizeof(zero));
	p += 8;
	user_stack_write(frames, p, &zero, sizeof(zero)); /* envp NULL */
	*rsp_out = sp;
	return 0;
}

static const struct ramdisk_file *lookup_program_path(const char *name) {
	struct ramdisk_file *file = ramdisk_find(name);
	return (file != NULL && !file->is_dir) ? file : NULL;
}

static const struct ramdisk_file *ramdisk_lookup_program(const char *name) {
	const struct ramdisk_file *file = lookup_program_path(name);
	if (file != NULL || name[0] == '/')
		return file; /* exact hit, or absolute miss -> NULL */
	char path[PATH_BUF];
	int n = snprintf(path, sizeof(path), "/bin/%s", name);
	if (n >= 0 && (size_t)n < sizeof(path)) {
		file = lookup_program_path(path);
		if (file != NULL)
			return file;
	}
	n = snprintf(path, sizeof(path), "/%s", name);
	if (n >= 0 && (size_t)n < sizeof(path))
		file = lookup_program_path(path);
	return file;
}

static int elf_run_argv(const char *name, int argc, const char *const argv[]) {
	const char *synthetic[1];
	if (argc <= 0 || argv == NULL) {
		synthetic[0] = name;
		argv = synthetic;
		argc = 1;
	}
	if (argc > ARG_MAX) {
		printf("elf: too many arguments\n");
		return -1;
	}
	uint64_t depth = usermode_depth();
	if (depth >= UM_MAX_DEPTH) {
		printf("elf: spawn nesting too deep\n");
		return -1;
	}
	const void *image = NULL;
	uint64_t size = 0;
	const struct ramdisk_file *file = ramdisk_lookup_program(name);
	if (file != NULL) {
		image = file->data;
		size = file->size;
	} else {
		const struct mb2_tag_module *mod = find_module(name);
		if (mod == NULL) {
			printf("elf: '%s' not found\n", name);
			return -1;
		}
		if (mod->mod_end <= mod->mod_start) {
			printf("elf: '%s' is empty\n", name);
			return -1;
		}
		image = (const void *)PHYS_TO_VIRT(mod->mod_start);
		size = (uint64_t)mod->mod_end - mod->mod_start;
	}
	if (size == 0) {
		printf("elf: '%s' is empty\n", name);
		return -1;
	}
	if (size > ELF_MODULE_MAX_SIZE) {
		printf("elf: '%s' is too large (%lu bytes)\n", name, (unsigned long)size);
		return -1;
	}

	uint64_t pml4 = paging_new_address_space();
	if (pml4 == 0) {
		printf("elf: out of frames\n");
		return -1;
	}
	uint64_t entry = 0;
	uint64_t image_end = 0;
	int err = elf_load(pml4, image, (size_t)size, &entry, &image_end);
	if (err != ELF_OK) {
		printf("elf: '%s' : %s\n", name, elf_strerror(err));
		paging_destroy_address_space(pml4);
		return -1;
	}
	uint64_t stack_frames[USER_STACK_PAGES] = { 0 };
	if (map_user_stack(pml4, stack_frames) != 0) {
		printf("elf: '%s': could not map user stack\n", name);
		paging_destroy_address_space(pml4);
		return -1;
	}
	uint64_t user_rsp = 0;
	if (build_user_stack(stack_frames, argc, argv, &user_rsp) != 0) {
		printf("elf: '%s': could not build user stack\n", name);
		paging_destroy_address_space(pml4);
		return -1;
	}

	uint64_t kstack_top = (uint64_t)um_kstacks[depth] + UM_KSTACK_SIZE;
	uint64_t prev_pml4 = paging_current_pml4();
	uint64_t flags = cpu_irq_save();
	tss_set_rsp0(kstack_top);
	paging_switch(pml4);
	uint64_t ret = usermode_enter(entry, user_rsp, kstack_top, 0x002ULL);
	fd_table_free(depth + 1);
	paging_switch(prev_pml4);
	if (depth > 0) {
		tss_set_rsp0((uint64_t)um_kstacks[depth - 1] + UM_KSTACK_SIZE);
	}
	cpu_irq_restore(flags);
	paging_destroy_address_space(pml4);
	return (int)ret;
}

int module_run_elf(const char *name, int argc, const char *const argv[]) {
	return elf_run_argv(name, argc, argv);
}

void module_list(void) {
	const size_t cmdline_offset = offsetof(struct mb2_tag_module, cmdline);
	printf("boot modules:\n");
	for (const struct mb2_tag *tag = mb2_find_tag_from(NULL, MB2_TAG_MODULE);
		 tag != NULL;
		 tag = mb2_find_tag_from(tag, MB2_TAG_MODULE)) {
		if (tag->size <= cmdline_offset) {
			continue;
		}
		const struct mb2_tag_module *mod = (const struct mb2_tag_module *)tag;
		if (mod->mod_end <= mod->mod_start) {
			continue;
		}
		printf("  %s (%lu bytes)\n", mod->cmdline, (unsigned long)((uint64_t)mod->mod_end - mod->mod_start));
	}
}

int module_run_flat(const char *name) {
	const struct mb2_tag_module *mod = find_module(name);
	if (mod == NULL) {
		printf("module: '%s' not found\n", name);
		return -1;
	}
	if (mod->mod_end <= mod->mod_start) {
		printf("module: '%s' is empty\n", name);
		return -1;
	}

	uint64_t size64 = (uint64_t)mod->mod_end - mod->mod_start;
	if (size64 == 0 || size64 > MODULE_MAX_SIZE) {
		printf("module: '%s' is too large (%lu bytes)\n", name, (unsigned long)size64);
		return -1;
	}

	size_t size = (size_t)size64;
	size_t pages = (size + FRAME_SIZE - 1) / FRAME_SIZE;
	const uint8_t *src = (const uint8_t *)PHYS_TO_VIRT(mod->mod_start);
	uint64_t pml4 = paging_kernel_pml4();
	size_t mapped = 0;

	for (size_t i = 0; i < pages; i++) {
		uint64_t frame = pmm_alloc_frame();
		if (frame == 0) {
			printf("module: out of frames\n");
			free_mapped_pages(mapped);
			return -1;
		}

		uint8_t *dst = (uint8_t *)PHYS_TO_VIRT(frame);
		size_t offset = i * FRAME_SIZE;
		size_t chunk = size - offset;
		if (chunk > FRAME_SIZE) {
			chunk = FRAME_SIZE;
		}
		memset(dst, 0, FRAME_SIZE);
		memcpy(dst, src + offset, chunk);

		/* Upper half, no PTE_USER -> kernel page.  No PTE_NX -> executable. */
		if (map_page(pml4, MODULE_EXEC_BASE + offset, frame, PTE_PRESENT | PTE_WRITABLE) != 0) {
			printf("module: failed to map page %lu\n", (unsigned long)i);
			pmm_free_frame(frame);
			free_mapped_pages(mapped);
			return -1;
		}
		mapped++;
	}

	module_entry_fn entry = (module_entry_fn)(uintptr_t)MODULE_EXEC_BASE;
	entry();

	free_mapped_pages(mapped);
	return 0;
}
