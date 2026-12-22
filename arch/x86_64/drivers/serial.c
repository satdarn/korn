#include <stdint.h>
#include "arch/x86_64/port.h"
#include "arch/x86_64/serial.h"
#include <stddef.h>

#define COM1 0x3F8

void serial_init() {
	port_outb(COM1 + 1, 0x00); // disable interrupts
	port_outb(COM1 + 3, 0x80); // enable dlab
	port_outb(COM1 + 0, 0x03); // set the lo byte of divisor
	port_outb(COM1 + 1, 0x00); // set the hi byte of divisor
	port_outb(COM1 + 3, 0x03); // 8 bits, no parity, one stop bit
	port_outb(COM1 + 2, 0xC7); // En FIFO, clear them, 14 byte thresh
	port_outb(COM1 + 4, 0x0B); // IRQ En, RTS/DSR set
}

static int serial_tx_ready() {
	return (port_inb(COM1 + 5) & 0x20) != 0; /* LSR bit 5: THR empty */
}

void serial_write_char(char c) {
	while (!serial_tx_ready()) {
	}
	port_outb(COM1, (uint8_t)c);
}

void serial_write_str(const char *s) {
	for (size_t i = 0; s[i] != '\0'; i++) {
		serial_write_char(s[i]);
	}
}

void serial_write_hex(uint64_t value) {
	serial_write_str("0x");
	for (int shift = 60; shift >= 0; shift -= 4) {
		uint8_t nibble = (value >> shift) & 0xF;
		serial_write_char(nibble < 10 ? '0' + nibble : 'A' + (nibble - 10));
	}
}

void serial_write_dec(uint64_t value) {
	char buf[20];
	int i = 0;

	if (value == 0) {
		serial_write_char('0');
		return;
	}
	while (value > 0) {
		buf[i++] = '0' + (value % 10);
		value /= 10;
	}
	while (i-- > 0) {
		serial_write_char(buf[i]);
	}
}
