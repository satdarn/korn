#include "arch/x86_64/paging.h"
#include "arch/x86_64/memlayout.h"
#include "kernel/pmm.h"
#include "lib/stdio.h"
#include "lib/string.h"

#define ADDR_MASK 0x000FFFFFFFFFF000ULL
#define LEAF_FLAGS (PTE_WRITABLE | PTE_USER | PTE_PWT | PTE_PCD | PTE_GLOBAL | PTE_NX)

#define IDX4(v) (((v) >> 39) & 0x1FF)
#define IDX3(v) (((v) >> 30) & 0x1FF)
#define IDX2(v) (((v) >> 21) & 0x1FF)
#define IDX1(v) (((v) >> 12) & 0x1FF)

#define HUGE_SIZE (2ULL << 20)
#define GIB (1ULL << 30)

#define PML4_DIRECT_MAP 256
#define PML4_KERNEL_HEAP 257

static uint64_t kernel_pml4; /* physical address of the master PML4 */

/* Page tables are physical frames; the kernel reaches them through the direct map. */
static inline uint64_t *phys_to_virt(uint64_t p) {
	return (uint64_t *)PHYS_TO_VIRT(p);
}

static inline void invlpg(uint64_t v) {
	asm volatile("invlpg (%0)" ::"r"(v) : "memory");
}

static int canonical(uint64_t v) {
	uint64_t top = v >> 47;
	return top == 0 || top == 0x1FFFF;
}

uint64_t paging_current_pml4(void) {
	uint64_t cr3;
	asm volatile("mov %%cr3, %0" : "=r"(cr3));
	return cr3 & ADDR_MASK;
}

uint64_t paging_kernel_pml4(void) {
	return kernel_pml4;
}

void paging_switch(uint64_t pml4_phys) {
	asm volatile("mov %0, %%cr3" ::"r"(pml4_phys) : "memory");
}

static uint64_t alloc_table(void) {
	uint64_t frame = pmm_alloc_frame();
	if (frame != 0) {
		memset(phys_to_virt(frame), 0, FRAME_SIZE);
	}
	return frame;
}

/* Returns the next-level table, or NULL (absent and !create, huge page, or out of frames). */
static uint64_t *next_table(uint64_t *table, uint64_t idx, uint64_t flags, int create) {
	uint64_t e = table[idx];
	if (e & PTE_PRESENT) {
		if (e & PTE_HUGE) {
			return NULL;
		}
		if ((flags & PTE_USER) && !(e & PTE_USER)) {
			table[idx] = e | PTE_USER;
		}
		return phys_to_virt(e & ADDR_MASK);
	}
	if (!create) {
		return NULL;
	}
	uint64_t frame = alloc_table();
	if (frame == 0) {
		return NULL;
	}
	table[idx] = frame | PTE_PRESENT | PTE_WRITABLE | ((flags & PTE_USER) ? PTE_USER : 0);
	return phys_to_virt(frame);
}

int map_page(uint64_t pml4_phys, uint64_t virt, uint64_t phys, uint64_t flags) {
	if (!canonical(virt) || (virt & 0xFFF) || (phys & 0xFFF)) {
		return -1;
	}
	flags &= LEAF_FLAGS;
	/* policy: lower half is user space, upper half is kernel */
	if ((virt < USER_TOP) != ((flags & PTE_USER) != 0)) {
		return -1;
	}

	uint64_t *l4 = phys_to_virt(pml4_phys);
	uint64_t *l3 = next_table(l4, IDX4(virt), flags, 1);
	if (!l3)
		return -1;
	uint64_t *l2 = next_table(l3, IDX3(virt), flags, 1);
	if (!l2)
		return -1;
	uint64_t *l1 = next_table(l2, IDX2(virt), flags, 1);
	if (!l1)
		return -1;

	uint64_t i = IDX1(virt);
	if (l1[i] & PTE_PRESENT) {
		return -1;
	}
	l1[i] = (phys & ADDR_MASK) | flags | PTE_PRESENT;
	invlpg(virt);
	return 0;
}

uint64_t unmap_page(uint64_t pml4_phys, uint64_t virt) {
	if (!canonical(virt))
		return 0;
	uint64_t *l4 = phys_to_virt(pml4_phys);
	uint64_t *l3 = next_table(l4, IDX4(virt), 0, 0);
	if (!l3)
		return 0;
	uint64_t *l2 = next_table(l3, IDX3(virt), 0, 0);
	if (!l2)
		return 0;
	uint64_t *l1 = next_table(l2, IDX2(virt), 0, 0);
	if (!l1)
		return 0;

	uint64_t i = IDX1(virt);
	if (!(l1[i] & PTE_PRESENT))
		return 0;
	uint64_t frame = l1[i] & ADDR_MASK;
	l1[i] = 0;
	invlpg(virt);
	return frame;
}

int virt_to_phys(uint64_t pml4_phys, uint64_t virt, uint64_t *out) {
	if (!canonical(virt))
		return -1;
	uint64_t *t = phys_to_virt(pml4_phys);
	uint64_t e = t[IDX4(virt)];
	if (!(e & PTE_PRESENT))
		return -1;

	t = phys_to_virt(e & ADDR_MASK);
	e = t[IDX3(virt)];
	if (!(e & PTE_PRESENT))
		return -1;
	if (e & PTE_HUGE) {
		*out = (e & 0x000FFFFFC0000000ULL) | (virt & 0x3FFFFFFFULL);
		return 0;
	}

	t = phys_to_virt(e & ADDR_MASK);
	e = t[IDX2(virt)];
	if (!(e & PTE_PRESENT))
		return -1;
	if (e & PTE_HUGE) {
		*out = (e & 0x000FFFFFFFE00000ULL) | (virt & 0x1FFFFFULL);
		return 0;
	}

	t = phys_to_virt(e & ADDR_MASK);
	e = t[IDX1(virt)];
	if (!(e & PTE_PRESENT))
		return -1;
	*out = (e & ADDR_MASK) | (virt & 0xFFF);
	return 0;
}

/* The boot code mapped the first GiB of RAM at DIRECT_MAP_BASE; cover the rest. */
static void extend_direct_map(uint64_t end_phys) {
	uint64_t *pml4 = phys_to_virt(kernel_pml4);
	uint64_t *pdpt = phys_to_virt(pml4[PML4_DIRECT_MAP] & ADDR_MASK);

	for (uint64_t addr = 0; addr < end_phys; addr += HUGE_SIZE) {
		uint64_t gb = addr / GIB;
		if (!(pdpt[gb] & PTE_PRESENT)) {
			uint64_t pd = alloc_table();
			if (pd == 0) {
				printf("paging: out of frames extending direct map\n");
				return;
			}
			pdpt[gb] = pd | PTE_PRESENT | PTE_WRITABLE;
		}
		uint64_t *pd = phys_to_virt(pdpt[gb] & ADDR_MASK);
		uint64_t i = (addr % GIB) / HUGE_SIZE;
		if (!(pd[i] & PTE_PRESENT)) {
			pd[i] = addr | PTE_PRESENT | PTE_WRITABLE | PTE_HUGE | PTE_NX;
		}
	}
}

void paging_init(void) {
	kernel_pml4 = paging_current_pml4();
	uint64_t *pml4 = phys_to_virt(kernel_pml4);

	/* 1. direct map of all RAM, not just the first GiB */
	extend_direct_map(pmm_max_phys());

	/* 2. Create the PML4 slot for the kernel heap now.  Every new address space copies
	 *    PML4[256..511] once; a slot created later would be missing from existing ones. */
	if (!(pml4[PML4_KERNEL_HEAP] & PTE_PRESENT)) {
		uint64_t pdpt = alloc_table();
		if (pdpt == 0) {
			printf("paging: out of frames\n");
			return;
		}
		pml4[PML4_KERNEL_HEAP] = pdpt | PTE_PRESENT | PTE_WRITABLE;
	}

	/* 3. drop the boot identity map; the lower half now belongs to user space */
	pml4[0] = 0;
	paging_switch(kernel_pml4); /* reloading CR3 flushes the TLB */
}

uint64_t paging_new_address_space(void) {
	uint64_t frame = alloc_table();
	if (frame == 0)
		return 0;
	uint64_t *fresh = phys_to_virt(frame);
	uint64_t *kern = phys_to_virt(kernel_pml4);
	for (int i = 256; i < 512; i++) {
		fresh[i] = kern[i];
	}
	return frame;
}

void paging_destroy_address_space(uint64_t pml4_phys) {
	if (pml4_phys == 0 || pml4_phys == paging_kernel_pml4())
		return;

	uint64_t *l4 = phys_to_virt(pml4_phys);
	for (int i = 0; i < 256; i++) {
		if (!(l4[i] & PTE_PRESENT)) {
			continue;
		}
		uint64_t *pdpt = phys_to_virt(l4[i] & ADDR_MASK);
		for (uint64_t j = 0; j < 512; j++) {
			if (!(pdpt[j] & PTE_PRESENT)) {
				continue;
			}

			if(pdpt[j] & PTE_HUGE) {
				pdpt[j] = 0;
				continue;
			}

			uint64_t *pd = phys_to_virt(pdpt[j] & ADDR_MASK);
			for (uint64_t k = 0; k < 512; k++) {
				if (!(pd[k] & PTE_PRESENT)) {
					continue;
				}
				if (pd[k] & PTE_HUGE) {
					pd[k] = 0;
					continue;
				}

				uint64_t *pt = phys_to_virt(pd[k] & ADDR_MASK);
				for (uint64_t m = 0; m < 512; m++) {
					if (pt[m] & PTE_PRESENT) {
						pmm_free_frame(pt[m] & ADDR_MASK);
						pt[m] = 0;
					}
				}
				pmm_free_frame(pd[k] & ADDR_MASK);
			}
			pmm_free_frame(pdpt[j] & ADDR_MASK);
		}
		pmm_free_frame(l4[i] & ADDR_MASK);
		l4[i] = 0;
	}
	pmm_free_frame(pml4_phys);
}
