#include <stdint.h>
#include "arch/x86_64/gdt.h"

struct GdtPtr {
	uint16_t limit;
	uint64_t base;
} __attribute__((packed));

struct Tss {
	uint32_t reserved0;
	uint64_t rsp[3];
	uint64_t reserved1;
	uint64_t ist[7];
	uint64_t reserved2;
	uint16_t reserved3;
	uint16_t iomap_base;
} __attribute__((packed));

#define KCODE (()) // present ring0 code/data exec long 0b1001_1011
#define KDATA ()   // writable code/data present

static uint64_t gdt[7] __attribute__((aligned(16)));
static struct Tss tss __attribute__((aligned(16)));
static uint8_t double_fault_stack[4096 * 8] __attribute__((aligned(16)));

extern void gdt_load(struct GdtPtr *ptr, uint64_t code_selector, uint64_t data_selector);

extern void tss_load(uint64_t selector);

/*
 * a break down of a gdt entry
 * base -> 24 bit 
 * limit -> 16 bit 
 * flags -> 4 bits 
 * access -> 8 bits 
 * \ 63-56 Base (High bits)   \	 
 * \ 55-52 Flags              \
 * \ 51-48 Limit (High bits)  \ 
 * \ 47-40 Access bytes       \
 * \ 39-32 Base (Middle bits) \ 
 * \ 31-16 Base (Low bits)    \ 
 * \ 15-0  Limit (Low bits)   \
 *
 * 	Access Byte 
 * 	\ Present                    \ 7 
 * 	\ Descriptor privilege level \ 6, 5 
 * 	\ Descriptor Type bits 		 \ 4 
 * 	\ Executable bit             \ 3 
 * 	\ Direction/Conforming bit   \ 2 
 * 	\ Read/Write bit             \ 1 
 * 	\ Accessed bit               \ 0
 *
 * 	Flags 
 * 	\ Granularity \ 
 * 	\ Size Flag   \
 * 	\ Long Mode   \ 
 * 	\ Reserved    \
 */

#define BASE(x) (                            \
	(((uint64_t)(x) & 0xFFFF) << 16) |       \
	((((uint64_t)(x) >> 16) & 0xFF) << 32) | \
	((((uint64_t)(x) >> 24) & 0xFF) << 56))

#define LIMIT(x) (             \
	((uint64_t)(x) & 0xFFFF) | \
	((((uint64_t)(x) >> 8) & 0xFULL) << 48))

#define FLAGS(G, DB, L) (               \
	(((uint64_t)(G) & 0x1ULL) << 55) |  \
	(((uint64_t)(DB) & 0x1ULL) << 54) | \
	(((uint64_t)(L) & 0x1ULL) << 53))

#define ACCESS(P, DPL, S, E, DC, RW, A) ( \
	(((uint64_t)(P) & 0x1ULL) << 47) |    \
	(((uint64_t)(DPL) & 0x3ULL) << 45) |  \
	(((uint64_t)(S) & 0x1ULL) << 44) |    \
	(((uint64_t)(E) & 0x1ULL) << 43) |    \
	(((uint64_t)(DC) & 0x1ULL) << 42) |   \
	(((uint64_t)(RW) & 0x1ULL) << 41) |   \
	(((uint64_t)(A) & 0x1ULL) << 40))

#define KCODE_ACCESS ACCESS(1, 0, 1, 1, 0, 1, 0) /* P=1 DPL=0 S=1 E=1 DC=0 RW=1 A=0 -> 0x9A */
#define KDATA_ACCESS ACCESS(1, 0, 1, 0, 0, 1, 0) /* P=1 DPL=0 S=1 E=0 DC=0 RW=1 A=0 -> 0x92 */
#define UCODE_ACCESS ACCESS(1, 3, 1, 1, 0, 1, 0) /* -> 0xFA */
#define UDATA_ACCESS ACCESS(1, 3, 1, 0, 0, 1, 0) /* -> 0xF2 */
#define TSS_ACCESS ACCESS(1, 0, 0, 1, 0, 0, 1)	 /* P=1 DPL=0 S=0, type=1001b -> 0x89 */

void gdt_init(void) {
	uint64_t base = (uint64_t)&tss;
	uint64_t limit = (uint64_t)(sizeof(tss) - 1);
	gdt[0] = 0;
	gdt[1] = BASE(0) |
			 LIMIT(0) |
			 FLAGS(0, 0, 1) |
			 KCODE_ACCESS;
	gdt[2] = BASE(0) |
			 LIMIT(0) |
			 FLAGS(0, 0, 0) |
			 KDATA_ACCESS;
	gdt[3] = BASE(0) |
			 LIMIT(0) |
			 FLAGS(0, 0, 0) |
			 UDATA_ACCESS;
	gdt[4] = BASE(0) |
			 LIMIT(0) |
			 FLAGS(0, 0, 1) |
			 UCODE_ACCESS;

	gdt[5] = BASE(base) |
			 LIMIT(limit) |
			 TSS_ACCESS;
	gdt[6] = base >> 32;

	tss.iomap_base = sizeof(tss);
	tss.ist[0] = (uint64_t)double_fault_stack + sizeof(double_fault_stack);
	struct GdtPtr ptr = { sizeof(gdt) - 1, (uint64_t)gdt };
	gdt_load(&ptr, GDT_SEL_KERNEL_CODE, GDT_SEL_KERNEL_DATA);
	tss_load(GDT_SEL_TSS);
}
void tss_set_rsp0(uint64_t rsp0) {
	tss.rsp[0] = rsp0;
}
