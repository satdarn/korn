#pragma once
#include <stdint.h>
#include "lib/bool.h"
#include "lib/color.h"

void console_init(void);
void console_putc(char c);
void console_write(const char *s);
void console_clear(void);
void console_clear_line(void);
void console_set_color(uint8_t fg, uint8_t bg);
void console_set_serial_echo(bool enabled);
void console_cursor_move(int delta);
