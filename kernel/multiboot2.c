#include <stddef.h>
#include "kernel/multiboot2.h"
#include "lib/stdio.h"
#include "arch/x86_64/memlayout.h"

static const struct mb2_info *info;
static uint64_t info_phys;

void mb2_init(uint64_t info_addr) {
	info_phys = info_addr;
	/* The boot identity map is removed by paging_init(); use the direct map. */
	info = (const struct mb2_info *)PHYS_TO_VIRT(info_addr);
}

uint64_t mb2_info_start(void) {
	return info_phys;
}
uint64_t mb2_info_end(void) {
	return info_phys + info->total_size;
}

const struct mb2_tag *mb2_find_tag(uint32_t type) {
	const uint8_t *p = (const uint8_t *)info + sizeof(struct mb2_info);
	const uint8_t *end = (const uint8_t *)info + info->total_size;

	while (p + sizeof(struct mb2_tag) <= end) {
		const struct mb2_tag *tag = (const struct mb2_tag *)p;
		if (tag->type == MB2_TAG_END) {
			break;
		}
		if (tag->type == type) {
			return tag;
		}
		p += (tag->size + 7) & ~7u; /* tags are 8-byte aligned */
	}
	return NULL;
}

const struct mb2_tag *mb2_find_tag_from(const struct mb2_tag *after, uint32_t type) {
	const uint8_t *p = after ? (const uint8_t *)after + ((after->size + 7) & ~7u) : (const uint8_t *)info + sizeof(struct mb2_info);
	const uint8_t *end = (const uint8_t *)info + info->total_size;
	while (p + sizeof(struct mb2_tag) <= end) {
		const struct mb2_tag *tag = (const struct mb2_tag *)p;
		if (tag->type == MB2_TAG_END)
			break;
		if (tag->type == type)
			return tag;
		p += (tag->size + 7) & ~7u;
	}
	return NULL;
}

void mb2_dump_mmap(void) {
	const struct mb2_tag_mmap *t = (const struct mb2_tag_mmap *)mb2_find_tag(MB2_TAG_MMAP);
	if (t == NULL) {
		printf("no memory map from bootloader\n");
		return;
	}
	const uint8_t *p = (const uint8_t *)(t + 1);
	const uint8_t *end = (const uint8_t *)t + t->size;

	for (; p + t->entry_size <= end; p += t->entry_size) {
		const struct mb2_mmap_entry *e = (const struct mb2_mmap_entry *)p;
		printf("%016lx - %016lx  type %u\n", e->addr, e->addr + e->len, e->type);
	}
}
