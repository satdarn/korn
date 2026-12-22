#include "kernel/console.h"
#include "lib/bool.h"

#include "arch/x86_64/vga.h"
#include "arch/x86_64/serial.h"

static bool serial_echo = true;

void console_init(void) {
	serial_init();
	vga_init();
	vga_clear();
}
void console_putc(char c) {
	vga_putc(c);
	if (serial_echo) {
		if (c == '\n') {
			serial_write_char('\r');
		}
		if (c == '\b') {
			serial_write_char('\b');
			serial_write_char(' ');
			serial_write_char('\b');
		} else {
			serial_write_char(c);
		}
	}
}
void console_write(const char *s) {
	while (*s) {
		console_putc(*s++);
	}
}
void console_clear(void) {
	vga_clear();
}
void console_clear_line(void){
	vga_clear_line();
}
void console_set_color(uint8_t fg, uint8_t bg){
	vga_set_color(fg, bg);
}
void console_set_serial_echo(bool enabled) {
	serial_echo = enabled;
}
void console_cursor_move(int delta) {
	vga_cursor_move(delta);
}
