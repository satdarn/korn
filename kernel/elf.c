#include <stdint.h>
#include <stddef.h>
#include "kernel/elf.h"
#include "lib/string.h"
#include "lib/bool.h"
#include "arch/x86_64/memlayout.h"
#include "arch/x86_64/paging.h"
#include "kernel/pmm.h"

#define PAGE_MASK (~(uint64_t)(FRAME_SIZE - 1))

_Static_assert(sizeof(struct Elf64_Ehdr) == 64);
_Static_assert(sizeof(struct Elf64_Phdr) == 56);

int elf_load(uint64_t pml4_phys, const void *image, size_t size, uint64_t *entry_out, uint64_t *end_out) {
	if (image == NULL || entry_out == NULL || end_out == NULL) {
		return ELF_ERR_ARG;
	}
	if (size < sizeof(struct Elf64_Ehdr)) {
		return ELF_ERR_TRUNCATED;
	}
	const struct Elf64_Ehdr *eh = (const struct Elf64_Ehdr *)image;
	static const uint8_t magic[4] = { 0x7f, 'E', 'L', 'F' };
	if (memcmp(eh->e_ident, magic, 4) != 0) {
		return ELF_ERR_MAGIC;
	}
	if (eh->e_ident[EI_CLASS] != ELFCLASS64) {
		return ELF_ERR_CLASS;
	}
	if (eh->e_ident[EI_DATA] != ELFDATA2LSB) {
		return ELF_ERR_DATA;
	}
	if (eh->e_ident[EI_VERSION] != EV_CURRENT) {
		return ELF_ERR_VERSION;
	}
	if (eh->e_type != ET_EXEC) {
		return ELF_ERR_TYPE;
	}
	if (eh->e_machine != EM_X86_64) {
		return ELF_ERR_MACHINE;
	}
	if (eh->e_phentsize != sizeof(struct Elf64_Phdr) || eh->e_phnum == 0) {
		return ELF_ERR_PHDR;
	}

	uint64_t ph_bytes = (uint64_t)eh->e_phnum * sizeof(struct Elf64_Phdr);
	if (eh->e_phoff > size || ph_bytes > size - eh->e_phoff) {
		return ELF_ERR_TRUNCATED;
	}

	const struct Elf64_Phdr *ph = (const struct Elf64_Phdr *)((const uint8_t *)image + eh->e_phoff);
	uint64_t max_end = 0;
	bool loaded = false;
	bool entry_ok = false;

	for (uint64_t i = 0; i < eh->e_phnum; i++) {
		const struct Elf64_Phdr *p = &ph[i];
		if (p->p_type != PT_LOAD || p->p_memsz == 0) {
			continue;
		}
		if (p->p_filesz > p->p_memsz) {
			return ELF_ERR_RANGE;
		}
		if (p->p_offset > size || p->p_filesz > size - p->p_offset) {
			return ELF_ERR_TRUNCATED;
		}
		if (p->p_vaddr >= USER_TOP || p->p_memsz > USER_TOP - p->p_vaddr) {
			return ELF_ERR_RANGE;
		}
		if (p->p_vaddr < FRAME_SIZE) {
			return ELF_ERR_RANGE;
		}

		uint64_t seg_start = p->p_vaddr;
		uint64_t seg_file_end = seg_start + p->p_filesz;
		uint64_t seg_end = seg_start + p->p_memsz;
		uint64_t page_start = seg_start & PAGE_MASK;
		uint64_t page_end = (seg_end + FRAME_SIZE - 1) & PAGE_MASK;

		uint64_t flags = PTE_USER;
		if (p->p_flags & PF_W) {
			flags |= PTE_WRITABLE;
		}
		if (!(p->p_flags & PF_X)) {
			flags |= PTE_NX;
		}
		for (uint64_t v = page_start; v < page_end; v += FRAME_SIZE) {
			uint64_t existing;
			if (virt_to_phys(pml4_phys, v, &existing) == 0) {
				return ELF_ERR_OVERLAP;
			}
			uint64_t frame = pmm_alloc_frame();
			if (frame == 0) {
				return ELF_ERR_NOMEM;
			}
			uint8_t *dst = (uint8_t *)PHYS_TO_VIRT(frame);
			memset(dst, 0, FRAME_SIZE);
			uint64_t lo = v > seg_start ? v : seg_start;
			uint64_t page_limit = v + FRAME_SIZE;
			uint64_t hi = page_limit < seg_file_end ? page_limit : seg_file_end;
			if (lo < hi) {
				memcpy(dst + (lo - v),
					   (const uint8_t *)image + p->p_offset + (lo - seg_start),
					   (size_t)(hi - lo));
			}
			if (map_page(pml4_phys, v, frame, flags) != 0) {
				pmm_free_frame(frame);
				return ELF_ERR_MAP;
			}
		}

		if (eh->e_entry >= seg_start && eh->e_entry < seg_end) {
			entry_ok = true;
		}
		if (seg_end > max_end) {
			max_end = seg_end;
		}
		loaded = true;
	}
	if (!loaded) {
		return ELF_ERR_EMPTY;
	}
	if (!entry_ok) {
		return ELF_ERR_ENTRY;
	}
	*entry_out = eh->e_entry;
	*end_out = max_end;
	return ELF_OK;
}
const char *elf_strerror(int err) {
	switch (err) {
	case ELF_OK:
		return "ok";
	case ELF_ERR_ARG:
		return "bad argument";
	case ELF_ERR_TRUNCATED:
		return "truncated image";
	case ELF_ERR_MAGIC:
		return "bad ELF magic";
	case ELF_ERR_CLASS:
		return "not ELF64";
	case ELF_ERR_DATA:
		return "not little-endian";
	case ELF_ERR_VERSION:
		return "bad ELF version";
	case ELF_ERR_TYPE:
		return "not ET_EXEC";
	case ELF_ERR_MACHINE:
		return "not x86_64";
	case ELF_ERR_PHDR:
		return "bad program header table";
	case ELF_ERR_RANGE:
		return "segment out of user range";
	case ELF_ERR_OVERLAP:
		return "overlapping segments";
	case ELF_ERR_NOMEM:
		return "out of frames";
	case ELF_ERR_MAP:
		return "map_page failed";
	case ELF_ERR_ENTRY:
		return "entry not in a loaded segment";
	case ELF_ERR_EMPTY:
		return "no PT_LOAD segments";
	default:
		return "unknown";
	}
}
