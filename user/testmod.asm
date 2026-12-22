; A tiny ring-0 test module.
;
; Built as a raw flat binary with `nasm -f bin`.  The kernel copies this blob
; into an executable kernel page and calls the first byte as a C function.
; The code is position-independent except for the fixed direct-map VGA address.

bits 64

%define COM1_STATUS 0x3f8 + 5
%define COM1_DATA   0x3f8
%define VGA_ROW_1   0xffff8000000b8000 + 160

section .text

global _start
_start:
	cld
	; Print over serial so the marker is visible in QEMU's -serial output.
	mov dx, COM1_STATUS
	lea rsi, [rel serial_msg]
.serial_next:
	lodsb
	test al, al
	jz .vga
	mov r8b, al
.serial_wait:
	in al, dx
	test al, 0x20
	jz .serial_wait
	mov al, r8b
	mov dx, COM1_DATA
	out dx, al
	mov dx, COM1_STATUS
	jmp .serial_next

	; Also write a marker to VGA row 1 using the kernel direct map.
.vga:
	mov rdi, VGA_ROW_1
	lea rsi, [rel vga_msg]
	mov ecx, 80
.vga_next:
	lodsb
	mov ah, 0x0f
	mov word [rdi], ax
	add rdi, 2
	loop .vga_next

	xor eax, eax
	ret

serial_msg:
	db "\r\n[testmod] ring-0 flat module ran\r\n", 0

vga_msg:
	db "[testmod] ring-0 flat module ran"
	times 80 - ($ - vga_msg) db ' '
