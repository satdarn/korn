#pragma once
#include <stdint.h>

#define PTE_PRESENT  (1ULL << 0)
#define PTE_WRITABLE (1ULL << 1)
#define PTE_USER     (1ULL << 2)
#define PTE_PWT      (1ULL << 3)
#define PTE_PCD      (1ULL << 4)
#define PTE_ACCESSED (1ULL << 5)
#define PTE_DIRTY    (1ULL << 6)
#define PTE_HUGE     (1ULL << 7)
#define PTE_GLOBAL   (1ULL << 8)
#define PTE_NX       (1ULL << 63)

void     paging_init(void);                 /* call once, after pmm_init() */
uint64_t paging_kernel_pml4(void);          /* physical address of the master PML4 */
uint64_t paging_current_pml4(void);
void     paging_switch(uint64_t pml4_phys);
uint64_t paging_new_address_space(void);    /* new PML4: lower half empty, upper half shared with kernel */
void paging_destroy_address_space(uint64_t pml4_phys);

int      map_page(uint64_t pml4_phys, uint64_t virt, uint64_t phys, uint64_t flags);
uint64_t unmap_page(uint64_t pml4_phys, uint64_t virt);   /* returns the frame, 0 if nothing was mapped */
int      virt_to_phys(uint64_t pml4_phys, uint64_t virt, uint64_t *out);  /* 0 ok, -1 unmapped */
