#include <stdint.h>
#include "lib/stdio.h"
#include "lib/bool.h"

#include "kernel/console.h"
#include "kernel/module.h"
#include "kernel/pmm.h"
#include "kernel/shell.h"
#include "kernel/multiboot2.h"
#include "kernel/ramdisk.h"

#include "arch/x86_64/gdt.h"
#include "arch/x86_64/idt.h"
#include "arch/x86_64/paging.h"
#include "arch/x86_64/keyboard.h"
#include "arch/x86_64/cpu.h"

void kernel_main(uint64_t mb_info_addr) {
	console_init();
	gdt_init();
	idt_init();
	mb2_init(mb_info_addr);
	pmm_init();
	paging_init();
	if (ramdisk_init() != 0)
		printf("ramdisk: unavailable, file syscalls disabled\n");
	keyboard_init();
	interrupts_enable();
	shell_run();
	for (;;) {
		cpu_hlt();
	}
}
