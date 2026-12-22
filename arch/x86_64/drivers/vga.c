#include <stddef.h>
#include "lib/color.h"
#include "arch/x86_64/port.h"
#include "arch/x86_64/vga.h"
#include "arch/x86_64/memlayout.h"

#define VGA_CRTC_INDEX 0x3D4
#define VGA_CRTC_DATA 0x3D5

#define VGA_CRTC_CURSOR_START 0x0A
#define VGA_CRTC_CURSOR_END 0x0B
#define VGA_CRTC_CURSOR_HIGH 0x0E
#define VGA_CRTC_CURSOR_LOW 0x0F

const size_t NUM_COLS = 80;
const size_t NUM_ROWS = 25;

typedef struct {
	uint8_t character;
	uint8_t color;
} Char;

static Char *buffer = (Char *)PHYS_TO_VIRT(0xb8000);
static size_t col = 0;
static size_t row = 0;
static uint8_t color = VGA_COLOR_GREEN | VGA_COLOR_BLACK << 4;

void vga_init() {
	col = 0;
	row = 0;
	vga_set_color(VGA_COLOR_GREEN, VGA_COLOR_BLACK);
	vga_clear();
	vga_cursor_enable();
}

void vga_clear_row(size_t row) {
	Char empty = {
		.character = ' ',
		.color = color,
	};
	for (size_t col = 0; col < NUM_COLS; col++) {
		buffer[col + NUM_COLS * row] = empty;
	}
	vga_cursor_update();
}

void vga_clear_line() {
	vga_clear_row(row);
	col = 0;
	vga_cursor_update();
}

void vga_clear() {
	for (size_t i = 0; i < NUM_ROWS; i++) {
		vga_clear_row(i);
	}
	row = 0;
	col = 0;
	vga_cursor_update();
}

void vga_newline() {
	col = 0;
	if (row < NUM_ROWS - 1) {
		row++;
		return;
	}
	for (size_t row = 1; row < NUM_ROWS; row++) {
		for (size_t col = 0; col < NUM_COLS; col++) {
			Char character = buffer[col + NUM_COLS * row];
			buffer[col + NUM_COLS * (row - 1)] = character;
		}
	}
	vga_clear_row(NUM_ROWS - 1);
	vga_cursor_update();
}

void vga_putc(char c) {
	if (c == '\n') {
		vga_newline();
		return;
	}
	if (c == '\t') {
		vga_putc(' ');
		vga_putc(' ');
		vga_putc(' ');
		vga_putc(' ');
		return;
	}
	if (c == '\b') {
		if (col > 0)
			col--;
		buffer[col + NUM_COLS * row] = (Char){ .character = ' ', .color = color };
		vga_cursor_update();
		return;
	}

	if (col >= NUM_COLS) {
		vga_newline();
	}

	buffer[col + NUM_COLS * row] = (Char){
		.character = (uint8_t)c,
		.color = color,
	};

	col++;
	vga_cursor_update();
}

void vga_write(const char *str) {
	while (*str) {
		vga_putc(*str++);
	}
}

void vga_set_color(uint8_t fg, uint8_t bg) {
	color = fg | bg << 4;
}

static void crtc_write(uint8_t index, uint8_t value) {
	port_outb(VGA_CRTC_INDEX, index);
	port_outb(VGA_CRTC_DATA, value);
}

void vga_cursor_update(void) {
	uint16_t position = (uint16_t)(row * NUM_COLS + col);
	crtc_write(VGA_CRTC_CURSOR_LOW, (uint8_t)(position & 0xFF));
	crtc_write(VGA_CRTC_CURSOR_HIGH, (uint8_t)(position >> 8));
}
void vga_cursor_enable(void) {
	/* scanlines 14-15; bit 5 clear = enabled. Blink is automatic. */
	crtc_write(VGA_CRTC_CURSOR_START, 0x0E);
	crtc_write(VGA_CRTC_CURSOR_END, 0x0F);
	vga_cursor_update();
}

void vga_cursor_disable(void) {
	crtc_write(VGA_CRTC_CURSOR_START, 0x20); /* bit 5 = cursor off */
}

void vga_cursor_move(int delta) {
	size_t pos = (size_t)((int)(row * NUM_COLS + col) + delta);
	if (pos <= 0) {
		pos = 0;
	}
	if (pos >= (size_t)((int)(NUM_ROWS * NUM_COLS))) {
		pos = (int)(NUM_ROWS * NUM_COLS) - 1;
	}
	row = (size_t)pos / NUM_COLS;
	col = (size_t)pos % NUM_COLS;
	vga_cursor_update();
}
