global gdt_load 
global tss_load 

section .text 
bits 64 
;		rdi		    rsi			    rdx
; void gdt_load(struct GdtPtr *ptr, uint64_t code_selector, uint64_t data_selector) 
gdt_load: 
	lgdt [rdi]
	mov ax, dx 
	; setting the segment regiesters  
	mov ds, ax  
	mov es, ax 
	mov ss, ax 
	xor eax, eax 
	mov fs, ax 
	mov gs, ax 
	pop rax 
	push rsi 
	push rax 
	retfq 

;void tss_load(uint64_t selector) 
tss_load:
	ltr di 
	ret

