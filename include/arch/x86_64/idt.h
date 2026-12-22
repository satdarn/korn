#pragma once

#include <stdint.h>

struct InterruptFrame {
	uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
	uint64_t rdi, rsi, rbp, rdx, rcx, rbx, rax;
	uint64_t vector;
	uint64_t error;
	uint64_t rip;
	uint64_t cs;
	uint64_t rflags;
	uint64_t rsp; /* only valid if cs&3 == 3 */
	uint64_t ss;  /* only valid if cs&3 == 3 */
};
typedef void (*irq_handler_t)(struct InterruptFrame *frame);

void idt_init();
void interrupts_enable();
void irq_register(uint8_t irq, irq_handler_t handler);
void interrupt_handler(struct InterruptFrame *frame);
