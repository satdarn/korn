#pragma once 
#include <stdint.h>
#include <stddef.h>

void vga_init(void);
void vga_clear(void);
void vga_clear_line(void);
void vga_putc(char c);
void vga_write(const char *str);
void vga_set_color(uint8_t fg, uint8_t bg);
void vga_cursor_update(void);
void vga_cursor_enable(void);
void vga_cursor_disable(void);
void vga_cursor_move(int delta);
