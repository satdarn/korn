#pragma once
#include <stdint.h>
#include <stddef.h>

#define FRAME_SIZE 4096

void     pmm_init(void);
uint64_t pmm_alloc_frame(void);          /* physical address, or 0 on failure */
void     pmm_free_frame(uint64_t addr);
size_t   pmm_total_frames(void);
size_t   pmm_free_frames(void);
uint64_t pmm_max_phys(void);             /* end of the highest usable RAM region */
