default rel
global elf_call_user_stack
global usermode_enter
global usermode_exit
global usermode_depth

section .bss 
align 8 
elf_saved_rsp: resq 1 
um_saved_rsp: resq 16 
um_depth: resq 1 

section .text 
bits 64 

elf_call_user_stack:
	push rbx 
	push rbp 
	push r12
	push r13
	push r14
	push r15
	mov [rel elf_saved_rsp], rsp 
	mov rbx, rdi
	mov rsp, rsi 
	xor ebp, ebp 
	call rbx 
	mov rsp, [rel elf_saved_rsp]
	pop r15	
	pop r14	
	pop r13	
	pop r12	
	pop rbp	
	pop rbx	
	ret

usermode_enter:
	push rbx 
	push rbp 
	push r12
	push r13
	push r14
	push r15
	mov rax, [rel um_depth]
	lea r8, [rel um_saved_rsp]
	mov [r8 + rax*8], rsp 
	inc rax 
	mov [rel um_depth], rax 
	mov rsp, rdx 
	mov ax, 0x1B
	mov ds, ax 
	mov es, ax 
	push qword 0x1B 
	push rsi 
	push rcx 
	push qword 0x23 
	push rdi 
	iretq

usermode_depth:
	mov rax, [rel um_depth]
	ret

usermode_exit:
	mov rax, rdi 
	mov rcx, [rel um_depth]
	dec rcx 
	mov [rel um_depth], rcx 
	lea r8, [rel um_saved_rsp]
	mov rsp, [r8, rcx*8]
	pop r15	
	pop r14	
	pop r13	
	pop r12	
	pop rbp	
	pop rbx	
	ret
