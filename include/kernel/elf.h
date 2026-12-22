#pragma once
#include <stdint.h>

#define EI_CLASS 4
#define EI_DATA 5
#define EI_VERSION 6

#define ELFCLASS64 2
#define ELFDATA2LSB 1
#define EV_CURRENT 1
#define ET_EXEC 2
#define EM_X86_64 62
#define PT_LOAD 1
#define PF_X 0x1
#define PF_W 0x2
#define PF_R 0x4

struct Elf64_Ehdr {
	uint8_t e_ident[16];
	uint16_t e_type;
	uint16_t e_machine;
	uint32_t e_version;
	uint64_t e_entry;
	uint64_t e_phoff;
	uint64_t e_shoff;
	uint32_t e_flags;
	uint16_t e_ehsize;
	uint16_t e_phentsize;
	uint16_t e_phnum;
	uint16_t e_shentsize;
	uint16_t e_shnum;
	uint16_t e_shstrndx;
} __attribute__((packed));

struct Elf64_Phdr {
	uint32_t p_type;
	uint32_t p_flags;
	uint64_t p_offset;
	uint64_t p_vaddr;
	uint64_t p_paddr;
	uint64_t p_filesz;
	uint64_t p_memsz;
	uint64_t p_align;
} __attribute__((packed));

enum elf_error {
	ELF_OK = 0,
	ELF_ERR_ARG,
	ELF_ERR_TRUNCATED,
	ELF_ERR_MAGIC,
	ELF_ERR_CLASS,
	ELF_ERR_DATA,
	ELF_ERR_VERSION,
	ELF_ERR_TYPE,
	ELF_ERR_MACHINE,
	ELF_ERR_PHDR,
	ELF_ERR_RANGE,
	ELF_ERR_OVERLAP,
	ELF_ERR_NOMEM,
	ELF_ERR_MAP,
	ELF_ERR_ENTRY,
	ELF_ERR_EMPTY,
};

int elf_load(uint64_t pml4_phys, const void *image, size_t size, uint64_t *entry_out, uint64_t *end_out);

const char *elf_strerror(int err);
