bits 64

section .text
global _start
extern main

_start:
	xor ebp, ebp
	mov rdi, [rsp]
	lea rsi, [rsp + 8]
	and rsp, -16
	call main
	mov rdi, rax
	mov eax, 2
	int 0x80
.hang:
	hlt
	jmp .hang

section .note.GNU-stack noalloc noexec nowrite progbits
