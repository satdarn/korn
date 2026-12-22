global start 
extern long_mode_start

section .boot.text progbits alloc exec nowrite align=16
bits 32
start:
	mov esp, boot_stack_top
	mov edi, ebx 

	call check_multiboot
	call check_cpuid
	call check_long_mode

	call setup_page_tables
	call enable_paging

	lgdt [boot_gdt.pointer]
	jmp boot_gdt.code_segment:long_mode_start
	hlt

check_multiboot:
	cmp eax, 0x36d76289
	jne .no_multboot
	ret
.no_multboot:
	mov al, "M"
	jmp error


check_cpuid:
	pushfd 
	pop eax
	mov ecx, eax
	xor eax, 1 << 21
	push eax 
	popfd 
	pushfd
	pop eax
	push ecx 
	popfd
	cmp eax, ecx 	
	je .no_cpuid
	ret
.no_cpuid:
	mov al, "C"
	jmp error 

check_long_mode:
	mov eax, 0x80000000
	cpuid 
	cmp eax, 0x80000001
	jb .no_long_mode
	
	mov eax, 0x80000001 
	cpuid 
	test edx, 1 << 29
	jz .no_long_mode
	ret

.no_long_mode:
	mov al, "L"
	jmp error



; Boot page tables.  Three views of the same first GiB of physical memory:
;   PML4[0]   -> pdpt_identity  virt 0x0000000000000000 + p   (TEMPORARY, dropped by paging_init)
;   PML4[256] -> pdpt_direct    virt 0xFFFF800000000000 + p   (direct map of RAM)
;   PML4[511] -> pdpt_kernel    virt 0xFFFFFFFF80000000 + p   (kernel image)
; All three end up at the same 512 x 2 MiB page directory.
setup_page_tables:
	; set up l4-l2 pagetables to identiy map the 
	; first 1GB of mem
	mov eax, pdpt_identity 
	or eax, 0b11 ; present (valid), writable flags 
	mov [pml4 + 0 * 8], eax 
	
	mov eax, pdpt_direct 
	or eax, 0b11 ; present (valid), writable flags 
	mov [pml4 + 256 * 8], eax 

	mov eax, pdpt_kernel
	or eax, 0b11 
	mov [pml4 + 511 * 8], eax 

	mov eax, pd 
	or eax, 0b11 
	mov [pdpt_identity + 0 * 8], eax 
	mov [pdpt_direct + 0 * 8], eax 
	mov [pdpt_kernel + 510 * 8], eax 
	; 0xFFFFFFFF80000000 is PDPT index 510
	mov ecx, 0 
.loop:
	; for each entry map to a 2mb page 
	mov eax, 0x200000
	mul ecx
	or eax, 0b10000011 ;huge page flag, vaild, writable
	mov [pd + ecx * 8], eax
	inc ecx
	cmp ecx, 512
	jne .loop
	ret

enable_paging:
	mov eax, pml4
	mov cr3, eax
	; enable PAE 
	mov eax, cr4
	or eax, 1 << 5 
	mov cr4, eax 
	; enable long mode 
	mov ecx, 0xC0000080
	rdmsr 
	or eax, (1 << 8) | (1 << 11)
	wrmsr
	; enable paging 
	mov eax, cr0
	or eax, (1 << 31) | (1 << 16)
	mov cr0, eax 
	ret
error:
	; "ERR: X" where ex is the err code
	mov dword [0xb8000], 0x0f520f45
	mov dword [0xb8004], 0x0F3A0F52	 
	mov dword [0xb8008], 0x0F200F20	 
	mov byte  [0xb800a], al
	hlt

section .boot.rodata progbits alloc noexec nowrite align=8
; Throwaway GDT, only used to enter 64-bit mode.  The real one is built by gdt_init().
boot_gdt:
	dq 0 
.code_segment: equ $ - boot_gdt
	dq (1 << 43) | (1 << 44) | (1 << 47) | (1 << 53)
.pointer:
	dw $ - boot_gdt - 1 
	dq boot_gdt 

section .boot.bss nobits alloc noexec write align=4096
align 4096 
pml4: resb 4096 
pdpt_identity: resb 4096
pdpt_direct: resb 4096
pdpt_kernel: resb 4096
pd: resb 4096 
boot_stack_bottom:
	resb 4096 * 4 
boot_stack_top:
