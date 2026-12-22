global long_mode_start
extern kernel_main
extern bss_start
extern bss_end
section .boot.text progbits alloc exec nowrite align=16
bits 64
long_mode_start:
	; load null into all data segment registers 
	mov ax, 0
	mov ss, ax
	mov ds, ax
	mov es, ax
	mov fs, ax
	mov gs, ax
	mov edi, edi
	mov rax, higher_half 
	jmp rax

; From here on we run at 0xFFFFFFFF80000000 + phys.
section .text 
bits 64 
higher_half: 
	; save mb_info_addr (passed in rdi/edi from boot); bss clear clobbers rdi
	mov rbx, rdi

	; clear .bss (kernel stack lives there, so set rsp after)
	mov rdi, bss_start
	mov rcx, bss_end
	sub rcx, rdi
	xor eax, eax
	rep stosb

	mov rsp, kernel_stack_top
	xor ebp, ebp 
	mov rdi, rbx
	call kernel_main 
.hang:
	cli 
	hlt 
	jmp .hang 
section .bss 
align 16 
kernel_stack_bottom:
	resb 4096 * 4
kernel_stack_top:
