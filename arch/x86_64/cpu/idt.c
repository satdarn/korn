#include <stddef.h>
#include <stdint.h>
#include "lib/stdio.h"
#include "kernel/console.h"
#include "arch/x86_64/cpu.h"
#include "arch/x86_64/gdt.h"
#include "arch/x86_64/idt.h"
#include "arch/x86_64/pic.h"
#include "kernel/syscall.h"
#include "arch/x86_64/usermode.h"

#define IDT_IRQ_BASE 0x20
#define IDT_IRQ_COUNT 16

#define IDT_GATE_PRESENT (1 << 7)
#define IDT_GATE_DPL0 (0b00 << 5)
#define IDT_GATE_DPL3 (0b11 << 5)
#define IDT_GATE_TYPE_INTERRUPT 0xE
#define IDT_ENTRY_TYPE_INTERRUPT (IDT_GATE_PRESENT | IDT_GATE_DPL0 | IDT_GATE_TYPE_INTERRUPT)
#define IDT_ENTRY_TYPE_USER_INTERRUPT (IDT_GATE_PRESENT | IDT_GATE_DPL3 | IDT_GATE_TYPE_INTERRUPT)

struct IdtEntry {
	uint16_t offset_low;
	uint16_t selector;
	uint8_t ist;
	uint8_t type;
	uint16_t offset_mid;
	uint32_t offset_high;
	uint32_t reserved;
} __attribute((packed));

struct IdtPtr {
	uint16_t limit;
	uint64_t base;
} __attribute((packed));

struct IdtEntry idt[256] __attribute((aligned(16)));
struct IdtPtr idt_ptr;

extern uint64_t isr_stub_table[48];
extern void isr_syscall(void);
static irq_handler_t irq_handlers[IDT_IRQ_COUNT] = { 0 };

static const char *exception_names[32] = {
	"Divide Error",
	"Debug",
	"NMI",
	"Breakpoint",
	"Overflow",
	"Bound Range Exceeded",
	"Invalid Opcode",
	"Device Not Available",
	"Double Fault",
	"Coprocessor Segment Overrun",
	"Invalid TSS",
	"Segment Not Present",
	"Stack-Segment Fault",
	"General Protection Fault",
	"Page Fault",
	"Reserved",
	"x87 Floating-Point",
	"Alignment Check",
	"Machine Check",
	"SIMD Floating-Point",
	"Virtualization",
	"Control Protection",
	"Reserved",
	"Reserved",
	"Reserved",
	"Reserved",
	"Reserved",
	"Reserved",
	"Hypervisor Injection",
	"VMM Communication",
	"Security",
	"Reserved",
};

static void exception_panic(struct InterruptFrame *frame) {
	cpu_cli();
	console_set_color(VGA_COLOR_WHITE, VGA_COLOR_RED);

	printf("\nKERNEL PANIC: %s\n", exception_names[frame->vector & 31]);
	printf("vector=%lu error=%016lx\n",
		   (unsigned long)frame->vector,
		   frame->error);
	printf("rip=%016lx cs=%04lx rflags=%016lx\n",
		   frame->rip,
		   (unsigned long)frame->cs,
		   frame->rflags);
	if ((frame->cs & 3) == 3) {
		printf("rsp=%016lx ss=%04lx\n",
			   frame->rsp,
			   (unsigned long)frame->ss);
	}
	if (frame->vector == 14) {
		uint64_t cr2;
		asm volatile("mov %%cr2, %0" : "=r"(cr2));
		printf("cr2=%016lx\n", cr2);
	}

	for (;;) {
		cpu_hlt();
	}
}

static void irq_dispatch(struct InterruptFrame *frame) {
	uint8_t irq = (uint8_t)(frame->vector - IDT_IRQ_BASE);
	uint16_t isr = pic_get_isr();
	/* Spurious master IRQ7: not actually in service -> no EOI. */
	if (irq == 7 && !(isr & (1 << 7))) {
		return;
	}
	/* Spurious slave IRQ15: EOI master only, the slave never raised. */
	if (irq == 15 && !(isr & (1 << 15))) {
		pic_eoi_master();
		return;
	}
	if (irq_handlers[irq] != NULL) {
		irq_handlers[irq](frame);
	}
	/* EOI after the handler so a device can't re-fire mid-handler. */
	if (irq >= 8) {
		pic_eoi_slave();
	}
	pic_eoi_master();
}

static void __attribute__((noreturn)) user_fault(struct InterruptFrame *frame) {
	printf("\nuser fault: %s vector=%lu error=%lx\n",
		   exception_names[frame->vector & 31],
		   (unsigned long)frame->vector,
		   (unsigned long)frame->error);
	printf("rip=%016lx rsp=%016lx\n",
		   (unsigned long)frame->rip,
		   (unsigned long)frame->rsp);
	if (frame->vector == 14) {
		uint64_t cr2;
		asm volatile("mov %%cr2, %0" : "=r"(cr2));
		printf("cr2=%016lx\n", (unsigned long)cr2);
	}
	usermode_exit(128 + frame->vector);
}
void interrupt_handler(struct InterruptFrame *frame) {
	if (frame->vector < 32) {
		if ((frame->cs & 3) == 3) {
			user_fault(frame);
		}
		exception_panic(frame);
	} else if (frame->vector < IDT_IRQ_BASE + IDT_IRQ_COUNT) {
		irq_dispatch(frame);
	} else if (frame->vector == 0x80) {
		syscall_dispatch(frame);
	} else {
		exception_panic(frame);
	}
}

void irq_register(uint8_t irq, irq_handler_t handler) {
	if (irq < IDT_IRQ_COUNT) {
		irq_handlers[irq] = handler;
	}
}

extern void idt_load(struct IdtPtr *idt_ptr);
void idt_set_entry(uint8_t vector, uint64_t isr_addr, uint16_t selector, uint8_t type) {
	idt[vector] = (struct IdtEntry){
		.offset_low = (uint16_t)(isr_addr >> 0),
		.selector = selector,
		.ist = 0,
		.type = type,
		.offset_mid = (uint16_t)(isr_addr >> 16),
		.offset_high = (uint32_t)(isr_addr >> 32),
		.reserved = 0,
	};
}

void idt_init() {
	pic_remap();

	for (uint8_t i = 0; i < 48; i++) {
		idt_set_entry(i, isr_stub_table[i], GDT_SELECTOR_CS_KERNEL, IDT_ENTRY_TYPE_INTERRUPT);
	}
	idt_set_entry(0x80, (uint64_t)isr_syscall, GDT_SELECTOR_CS_KERNEL, IDT_ENTRY_TYPE_USER_INTERRUPT);
	idt[8].ist = 1;
	idt_ptr.limit = (256 * sizeof(struct IdtEntry)) - 1;
	idt_ptr.base = (uint64_t)&idt;
	idt_load(&idt_ptr);
}

void interrupts_enable() {
	cpu_sti();
}
