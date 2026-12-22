#pragma once
#include <stdint.h>

/* Save RFLAGS and disable interrupts. */
static inline uint64_t cpu_irq_save(void) {
	uint64_t flags;
	asm volatile("pushfq; pop %0; cli" : "=r"(flags) :: "memory");
	return flags;
}

/* Restore interrupts if they were enabled in `flags`. */
static inline void cpu_irq_restore(uint64_t flags) {
	if (flags & (1ULL << 9)) {
		asm volatile("sti" ::: "memory");
	}
}

static inline void cpu_cli(void) {
	asm volatile("cli" ::: "memory");
}

static inline void cpu_sti(void) {
	asm volatile("sti" ::: "memory");
}

static inline void cpu_hlt(void) {
	asm volatile("hlt" ::: "memory");
}

/* Enable interrupts, halt until the next IRQ, then disable again. */
static inline void cpu_wait_irq(void) {
	asm volatile("sti; hlt; cli" ::: "memory");
}
