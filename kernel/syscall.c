#include <stdint.h>
#include <stddef.h>
#include "lib/bool.h"
#include "kernel/syscall.h"
#include "arch/x86_64/usermode.h"
#include "arch/x86_64/keyboard.h"
#include "kernel/module.h"
#include "kernel/pmm.h"
#include "lib/string.h"
#include "arch/x86_64/idt.h"
#include "arch/x86_64/memlayout.h"
#include "arch/x86_64/paging.h"
#include "arch/x86_64/usermode.h"
#include "kernel/console.h"
#include "kernel/ramdisk.h"

#define SPAWN_ARG_MAX 16
#define SPAWN_ARG_LEN 128

#define FD_MAX 16
#define FD_FIRST_DYNAMIC 3

enum fd_kind {
	FD_FREE = 0,
	FD_RAMDISK_FILE,
	FD_RAMDISK_DIR,
};

struct fd_entry {
	enum fd_kind kind;
	const struct ramdisk_file *file;
	uint64_t offset;
	uint64_t dir_index;
};

static char spawn_name[SPAWN_ARG_LEN];
static char spawn_args[SPAWN_ARG_MAX][SPAWN_ARG_LEN];
static const char *spawn_argv[SPAWN_ARG_MAX];

static struct fd_entry fd_table[UM_MAX_DEPTH + 1][FD_MAX];

static long fd_allocate(enum fd_kind kind, struct ramdisk_file *file) {
	uint64_t depth = usermode_depth();
	for (uint64_t fd = FD_FIRST_DYNAMIC; fd < FD_MAX; fd++) {
		if (fd_table[depth][fd].kind == FD_FREE) {
			fd_table[depth][fd].kind = kind;
			fd_table[depth][fd].offset = 0;
			fd_table[depth][fd].file = file;
			fd_table[depth][fd].dir_index = 0;
			return fd;
		}
	}
	return -1;
}
static long fd_free(long fd) {
	if (fd >= FD_MAX)
		return -1;
	fd_table[usermode_depth()][fd].kind = FD_FREE;
	return 0;
}

static bool direct_child_of(const char *dir, const char *path, const char **name_out, size_t *len_out) {
	if (strcmp(dir, "/") == 0) {
		if (path[0] != '/' || path[1] == '\0')
			return false;

		const char *name = path + 1;
		for (size_t i = 0; name[i] != '\0'; i++) {
			if (name[i] == '/')
				return false; /* deeper descendant */
		}
		*name_out = name;
		*len_out = strlen(name);
		return true;
	}

	size_t dir_len = strlen(dir);
	if (strncmp(path, dir, dir_len) != 0)
		return false;
	if (path[dir_len] != '/')
		return false;

	const char *name = path + dir_len + 1;
	if (name[0] == '\0')
		return false;

	for (size_t i = 0; name[i] != '\0'; i++) {
		if (name[i] == '/')
			return false; /* deeper descendant */
	}

	*name_out = name;
	*len_out = strlen(name);
	return true;
}

static bool user_mem_ok(uint64_t addr, uint64_t len) {
	if (addr >= USER_TOP || len > USER_TOP - addr) {
		return false;
	}
	uint64_t pml4 = paging_current_pml4();
	uint64_t end = addr + len;
	for (uint64_t page = addr & ~0xFFFULL; page < end; page += FRAME_SIZE) {
		uint64_t phys;
		if (virt_to_phys(pml4, page, &phys) != 0) {
			return false;
		}
	}
	return true;
}

static int copy_user_string(uint64_t uaddr, char *dst, size_t max) {
	if (uaddr == 0 || uaddr >= USER_TOP) {
		return -1;
	}
	for (size_t i = 0; i < max - 1; i++) {
		uint64_t a = uaddr + i;
		if (a >= USER_TOP) {
			return -1;
		}
		if ((i == 0 || (a & 0xFFFULL) == 0) && !user_mem_ok(a, 1)) {
			return -1;
		}
		char c = *(const char *)a;
		dst[i] = c;
		if (c == '\0') {
			return 0;
		}
	}
	return -1;
}

static long sys_write(uint64_t fd, uint64_t buf, uint64_t len) {
	if (fd != 1 || !user_mem_ok(buf, len)) {
		return -1;
	}
	const char *p = (const char *)buf;
	for (uint64_t i = 0; i < len; i++) {
		console_putc(p[i]);
	}
	return (long)len;
}

static long sys_read(uint64_t fd, uint64_t buf, uint64_t len) {
	if (len == 0 || !user_mem_ok(buf, len)) {
		return -1;
	}
	char *p = (char *)buf;
	uint64_t i = 0;
	if (fd == 0) {
		if (len == 0 || !user_mem_ok(buf, len))
			return -1;
		while (i < len) {
			struct KeyboardEvent event;
			keyboard_wait_event(&event);
			if (event.type != KEYBOARD_EVENT_TYPE_DOWN || event.repeat) {
				continue;
			}
			if (event.extended) {
				continue;
			}
			if (event.code == KEY_CODE_ENTER) {
				console_putc('\n');
				p[i++] = '\n';
				break;
			}
			if (event.code == KEY_CODE_BACKSPACE) {
				if (i > 0) {
					i--;
					console_putc('\b');
				}
				continue;
			}
			if (event.modifiers & KEYBOARD_MODIFIER_CTRL) {
				continue;
			}
			if (event.ascii != '\0') {
				p[i++] = event.ascii;
				console_putc(event.ascii);
			}
		}
		return (long)i;
	}

	uint64_t depth = usermode_depth();
	if (depth > UM_MAX_DEPTH || fd < FD_FIRST_DYNAMIC || fd >= FD_MAX)
		return -1;
	struct fd_entry *file = &fd_table[depth][fd];
	if (file->kind != FD_RAMDISK_FILE || file->file == NULL)
		return -1;
	if (len == 0)
		return 0;
	if (file->offset >= file->file->size)
		return 0; /* EOF */

	uint64_t count = file->file->size - file->offset;
	if (count > len)
		count = len;
	if (!user_mem_ok(buf, count))
		return -1;

	memcpy((void *)buf, file->file->data + file->offset, count);
	file->offset += count;
	return (long)count;
}

static long sys_spawn(uint64_t name_ptr, uint64_t argv_ptr) {
	if (copy_user_string(name_ptr, spawn_name, sizeof(spawn_name)) != 0) {
		return -1;
	}
	int argc = 0;
	if (argv_ptr != 0) {
		bool terminated = false;
		for (int i = 0; i < SPAWN_ARG_MAX; i++) {
			uint64_t slot = argv_ptr + (uint64_t)i * sizeof(uint64_t);
			if (!user_mem_ok(slot, sizeof(uint64_t))) {
				return -1;
			}
			uint64_t arg_ptr = 0;
			memcpy(&arg_ptr, (const void *)slot, sizeof(arg_ptr));
			if (arg_ptr == 0) {
				terminated = true;
				break;
			}
			if (copy_user_string(arg_ptr, spawn_args[i], SPAWN_ARG_LEN) != 0) {
				return -1;
			}
			spawn_argv[i] = spawn_args[i];
			argc++;
		}
		if (!terminated) {
			return -1;
		}
	}
	return module_run_elf(spawn_name, argc, argc > 0 ? spawn_argv : NULL);
}

static long sys_open(uint64_t path, uint64_t flags) {
	if (flags != 0)
		return -1;
	char path_buf[PATH_BUF];
	if (copy_user_string(path, path_buf, PATH_BUF) == -1)
		return -1;
	struct ramdisk_file *file = ramdisk_find(path_buf);
	if (file == NULL)
		return -1;
	return fd_allocate(file->is_dir ? FD_RAMDISK_DIR : FD_RAMDISK_FILE, file);
}

static long sys_readdir(uint64_t fd, uint64_t buf, uint64_t len) {
	uint64_t depth = usermode_depth();
	if (depth > UM_MAX_DEPTH || fd < FD_FIRST_DYNAMIC || fd >= FD_MAX)
		return -1;
	if (len == 0 || !user_mem_ok(buf, len))
		return -1;

	struct fd_entry *entry = &fd_table[depth][fd];
	if (entry->kind != FD_RAMDISK_DIR || entry->file == NULL ||
		!entry->file->is_dir)
		return -1;

	for (uint64_t i = entry->dir_index; i < ramdisk_count(); i++) {
		struct ramdisk_file *file = ramdisk_entry(i);
		const char *name;
		size_t name_len;

		if (!direct_child_of(entry->file->path, file->path, &name, &name_len))
			continue;

		if (name_len + 1 > len)
			return -1; /* buffer too small; don't advance dir_index */

		if (!user_mem_ok(buf, name_len + 1))
			return -1;

		memcpy((void *)buf, name, name_len);
		((char *)buf)[name_len] = '\0';
		entry->dir_index = i + 1;
		return (long)name_len; /* 0 is reserved for end-of-directory */
	}
	return 0;
}
static long sys_close(uint64_t fd) {
	if (fd < FD_FIRST_DYNAMIC || fd >= FD_MAX)
		return -1;
	if (fd_table[usermode_depth()][fd].kind == FD_FREE) {
		return -1;
	}
	return fd_free(fd);
}

void syscall_dispatch(struct InterruptFrame *frame) {
	switch (frame->rax) {
	case SYS_read:
		frame->rax = (uint64_t)sys_read(frame->rdi, frame->rsi, frame->rdx);
		break;
	case SYS_write:
		frame->rax = (uint64_t)sys_write(frame->rdi, frame->rsi, frame->rdx);
		break;
	case SYS_exit:
		usermode_exit(frame->rdi);
		break;
	case SYS_getpid:
		frame->rax = usermode_depth();
		break;
	case SYS_spawn:
		frame->rax = (uint64_t)sys_spawn(frame->rdi, frame->rsi);
		break;
	case SYS_open:
		frame->rax = (uint64_t)sys_open(frame->rdi, frame->rsi);
		break;
	case SYS_readdir:
		frame->rax = (uint64_t)sys_readdir(frame->rdi, frame->rsi, frame->rdx);
		break;
	case SYS_close:
		frame->rax = (uint64_t)sys_close(frame->rdi);
		break;
	case SYS_clear:
		console_clear();
		frame->rax = 0;
		break;
	default:
		frame->rax = (uint64_t)-1;
		break;
	}
}

void fd_table_free(uint64_t depth) {
	if (depth > UM_MAX_DEPTH)
		return;
	for (int i = 0; i < FD_MAX; i++) {
		fd_table[depth][i].kind = FD_FREE;
		fd_table[depth][i].offset = 0;
	}
}
