
#pragma once
#include <stdint.h>

/*
 * Virtual address space layout (48-bit, canonical):
 *
 *   0x0000000000000000 - 0x00007FFFFFFFFFFF   user space (per process, PML4 slots 0-255)
 *   0xFFFF800000000000 - ...                  direct map of ALL physical RAM (PML4 slot 256)
 *   0xFFFF808000000000 - ...                  kernel heap / kernel mappings   (PML4 slot 257)
 *   0xFFFFFFFF80000000 - ...                  kernel image, virt = KERNEL_VMA + phys (slot 511)
 */
#define USER_TOP          0x0000800000000000ULL
#define DIRECT_MAP_BASE   0xFFFF800000000000ULL
#define KERNEL_HEAP_BASE  0xFFFF808000000000ULL
#define KERNEL_VMA        0xFFFFFFFF80000000ULL

/* Reach any physical address through the direct map. */
#define PHYS_TO_VIRT(p)        ((void *)((uint64_t)(p) + DIRECT_MAP_BASE))
/* Inverse, ONLY for pointers inside the direct map (e.g. from a PMM frame). */
#define DIRECT_TO_PHYS(v)      ((uint64_t)(v) - DIRECT_MAP_BASE)
/* ONLY for addresses inside the kernel image (functions, static/global variables). */
#define KERNEL_IMAGE_TO_PHYS(v) ((uint64_t)(v) - KERNEL_VMA)
