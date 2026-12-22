ENTRY(start)

/* The kernel is loaded at 1 MiB physical but linked in the top 2 GiB of the
 * address space.  virt = KERNEL_VMA + phys for everything after the boot code. */

KERNEL_VMA = 0xFFFFFFFF80000000;

PHDRS
{
	boot_text PT_LOAD FLAGS(5); /* R X */
	boot_data PT_LOAD FLAGS(6); /* R W */
	text PT_LOAD FLAGS(5);
	rodata PT_LOAD FLAGS(4); /* R */
	data PT_LOAD FLAGS(6);
}

SECTIONS
{
	. = 1M;
	kernel_physical_start = .;

	.boot : ALIGN(8)
	{ 
		KEEP(*(.multiboot_header))
		*(.boot.text)
		*(.boot.rodata)
	} :boot_text

	. = ALIGN(4K);
	.boot.bss : { *(.boot.bss) } :boot_data

	. = ALIGN(4K);
	. += KERNEL_VMA;

	.text : AT(ADDR(.text) - KERNEL_VMA) 
	{ 
		*(.text .text.*) 
	} :text

	. = ALIGN(4K);
	.rodata : AT(ADDR(.rodata) - KERNEL_VMA) 
	{ 
		*(.rodata .rodata.*) 
	} :rodata

	. = ALIGN(4K);
	.data : AT(ADDR(.data) - KERNEL_VMA) 
	{ 
		*(.data .data.*) 
	} :data
	
	. = ALIGN(4K);
	.bss : AT(ADDR(.bss) - KERNEL_VMA) 
	{ 
		bss_start = .;
		*(.bss .bss.*) 
		*(COMMON)
		bss_end = .;
	} :data

	. = ALIGN(4K);
	kernel_end = .;
	kernel_physical_end = . - KERNEL_VMA;

	/DISCARD/ : { *(.comment) *(.note) *(.eh_frame*) }
}
