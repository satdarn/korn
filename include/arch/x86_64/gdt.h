#pragma once
#include <stdint.h>

/* Selector layout is chosen so SYSCALL/SYSRET can be used later:
 * STAR[47:32] = KERNEL_CODE, STAR[63:48] = 0x10 -> SYSRET gives CS=0x23, SS=0x1B. */
#define GDT_SEL_KERNEL_CODE 0x08
#define GDT_SEL_KERNEL_DATA 0x10
#define GDT_SEL_USER_DATA   (0x18 | 3)
#define GDT_SEL_USER_CODE   (0x20 | 3)
#define GDT_SEL_TSS         0x28

#define GDT_SELECTOR_CS_KERNEL GDT_SEL_KERNEL_CODE   /* name used by idt.c */

void gdt_init(void);
void tss_set_rsp0(uint64_t rsp0);   /* kernel stack used on ring3 -> ring0 transitions */
