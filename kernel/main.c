#include <stdint.h>

#include "kernel/shell.h"
#include "lib/stdio.h"
#include "kernel/console.h"
#include "kernel/multiboot2.h"
#include "lib/bool.h"
#include "kernel/pmm.h"
#include "arch/x86_64/keyboard.h"
#include "kernel/module.h"

#include "arch/x86_64/cpu.h"
#include "arch/x86_64/gdt.h"
#include "arch/x86_64/paging.h"
#include "arch/x86_64/idt.h"

void kernel_main(uint64_t mb_info_addr) {
	console_init();
	gdt_init();
	idt_init();
	mb2_init(mb_info_addr);
	pmm_init();
	paging_init();
	int ret = module_run_elf("hello", 0, NULL);
	printf("kernel_main: module_run_elf(hello) returned %d\n", ret);
	keyboard_init();
	interrupts_enable();
	shell_run();
	for (;;) {
		cpu_hlt();
	}
}
