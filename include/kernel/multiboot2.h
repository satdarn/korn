#pragma once
#include <stdint.h>

enum {
	MB2_TAG_END = 0,
	MB2_TAG_MODULE = 3,
	MB2_TAG_FRAMEBUFFER = 5,
	MB2_TAG_MMAP = 6,
	MB2_TAG_FRAMEBUFFER_INFO = 8,
};

enum {
	MB2_MMAP_AVAILABLE = 1,
	MB2_MMAP_RESERVED = 2,
	MB2_MMAP_ACPI_RECLAIMABLE = 3,
	MB2_MMAP_NVS = 4,
	MB2_MMAP_BAD = 5,
};

struct mb2_info {
	uint32_t total_size;
	uint32_t reserved;
} __attribute__((packed));

struct mb2_tag {
	uint32_t type;
	uint32_t size;
} __attribute__((packed));

struct mb2_mmap_entry {
	uint64_t addr;
	uint64_t len;
	uint32_t type;
	uint32_t zero;
} __attribute__((packed));

struct mb2_tag_mmap {
	uint32_t type;
	uint32_t size;
	uint32_t entry_size; /* stride between entries: use this, not sizeof */
	uint32_t entry_version;
	/* entries follow */
} __attribute__((packed));

struct mb2_tag_module {
	uint32_t type;
	uint32_t size;
	uint32_t mod_start; /* physical */
	uint32_t mod_end;
	char cmdline[];
} __attribute__((packed));

struct mb2_tag_framebuffer {
	uint32_t type;
	uint32_t size;
	uint32_t width;
	uint32_t height;
	uint32_t depth; // bits per pixel
} __attribute__((packed));

struct mb2_tag_framebuffer_info {
	uint32_t type;
	uint32_t size;
	uint64_t buffer_addr;
	uint32_t pitch; // bytes per row
	uint32_t width;
	uint32_t height;
	uint8_t bbp; // bits per pixel
	uint8_t framebuffer_type;
	uint8_t reserved;
} __attribute__((packed));

void mb2_init(uint64_t info_addr);
const struct mb2_tag *mb2_find_tag(uint32_t type);
const struct mb2_tag *mb2_find_tag_from(const struct mb2_tag *after, uint32_t type);
const struct mb2_tag_module *find_module(const char *name);
uint64_t mb2_info_start(void);
uint64_t mb2_info_end(void);
void mb2_dump_mmap(void);

