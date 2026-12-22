#include "kernel/pmm.h"
#include "kernel/multiboot2.h"
#include "lib/stdio.h"
#include "lib/string.h"

#define MAX_FRAMES (1ULL << 20) /* 4 GiB of physical memory */
#define WORD_BITS 64

/* Physical addresses; defined by the linker script. */
extern char kernel_physical_start[], kernel_physical_end[];

static uint64_t bitmap[MAX_FRAMES / WORD_BITS];
static size_t free_count;
static size_t total_count;
static size_t hint;
static uint64_t max_phys;

static int frame_used(uint64_t f) {
	return (bitmap[f / WORD_BITS] >> (f % WORD_BITS)) & 1;
}
static void frame_set(uint64_t f) {
	bitmap[f / WORD_BITS] |= (1ULL << (f % WORD_BITS));
}
static void frame_clear(uint64_t f) {
	bitmap[f / WORD_BITS] &= ~(1ULL << (f % WORD_BITS));
}

static void free_range(uint64_t start, uint64_t end) {
	uint64_t f = (start + FRAME_SIZE - 1) / FRAME_SIZE;
	uint64_t e = end / FRAME_SIZE;
	if (e > MAX_FRAMES)
		e = MAX_FRAMES;
	for (; f < e; f++) {
		if (frame_used(f)) {
			frame_clear(f);
			free_count++;
		}
	}
	if (e * FRAME_SIZE > max_phys)
		max_phys = e * FRAME_SIZE;
}

static void reserve_range(uint64_t start, uint64_t end) {
	uint64_t f = start / FRAME_SIZE;
	uint64_t e = (end + FRAME_SIZE - 1) / FRAME_SIZE;
	if (e > MAX_FRAMES)
		e = MAX_FRAMES;
	for (; f < e; f++) {
		if (!frame_used(f)) {
			frame_set(f);
			free_count--;
		}
	}
}

void pmm_init(void) {
	memset(bitmap, 0xFF, sizeof(bitmap));
	free_count = 0;
	max_phys = 0;

	const struct mb2_tag_mmap *t = (const struct mb2_tag_mmap *)mb2_find_tag(MB2_TAG_MMAP);

	if (t == NULL) {
		printf("pmm: no memory map\n");
		return;
	}

	const uint8_t *p = (const uint8_t *)(t + 1);
	const uint8_t *end = (const uint8_t *)t + t->size;
	for (; p + t->entry_size <= end; p += t->entry_size) {
		const struct mb2_mmap_entry *e = (const struct mb2_mmap_entry *)p;
		if (e->type == MB2_MMAP_AVAILABLE) {
			free_range(e->addr, e->addr + e->len);
		}
	}

	reserve_range(0, 0x100000);
	reserve_range((uint64_t)kernel_physical_start, (uint64_t)kernel_physical_end);
	reserve_range(mb2_info_start(), mb2_info_end());
	for (const struct mb2_tag *m = mb2_find_tag_from(NULL, MB2_TAG_MODULE);
		 m != NULL;
		 m = mb2_find_tag_from(m, MB2_TAG_MODULE)) {
		const struct mb2_tag_module *mod = (const struct mb2_tag_module *)m;
		reserve_range(mod->mod_start, mod->mod_end);
	}

	total_count = free_count;
	hint = 0;
}

uint64_t pmm_alloc_frame(void) {
	size_t words = MAX_FRAMES / WORD_BITS;
	for (size_t n = 0; n < words; n++) {
		size_t w = (hint + n) % words;
		if (bitmap[w] == ~0ULL)
			continue;
		unsigned bit = __builtin_ctzll(~bitmap[w]);
		uint64_t f = w * WORD_BITS + bit;
		frame_set(f);
		free_count--;
		hint = w;
		return f * FRAME_SIZE;
	}
	return 0;
}

void pmm_free_frame(uint64_t addr) {
	uint64_t f = addr / FRAME_SIZE;
	if ((addr % FRAME_SIZE) != 0 || f >= MAX_FRAMES || !frame_used(f)) {
		printf("pmm: bad free %lx\n", addr);
		return;
	}
	frame_clear(f);
	free_count++;
	if (f / WORD_BITS < hint)
		hint = f / WORD_BITS;
}

size_t pmm_total_frames(void) {
	return total_count;
}
size_t pmm_free_frames(void) {
	return free_count;
}
uint64_t pmm_max_phys(void) {
	return max_phys;
}
