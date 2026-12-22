#include <stdint.h>
#include "arch/x86_64/port.h"

#define PORT_PIC1_COMMAND 0x20
#define PORT_PIC1_DATA 0x21
#define PORT_PIC2_COMMAND 0xA0
#define PORT_PIC2_DATA 0xA1

#define IRQ0_TIMER 0x00
#define IRQ1_KEYBOARD 0x01
#define IRQ2_SLAVE 0x02

#define ICW1_INIT 0x10
#define ICW1_HAS_ICW4 0x01

#define ICW3_IRQ2_HAS_SLAVE (1 << IRQ2_SLAVE)

#define ICW4_MODE_8086 (1 << 0)

#define PIC_EOI 0x20
#define PIC_OFFSET_MASTER 0x20
#define PIC_OFFSET_SLAVE 0x28
#define PIC_OCW3_READ_ISR 0x0B

void pic_eoi_master() {
	port_outb(PORT_PIC1_COMMAND, PIC_EOI);
	port_wait();
}

void pic_eoi_slave() {
	port_outb(PORT_PIC2_COMMAND, PIC_EOI);
	port_wait();
}

void pic_remap() {
	port_outb(PORT_PIC1_COMMAND, ICW1_INIT | ICW1_HAS_ICW4);
	port_wait();
	port_outb(PORT_PIC2_COMMAND, ICW1_INIT | ICW1_HAS_ICW4);
	port_wait();
	port_outb(PORT_PIC1_DATA, PIC_OFFSET_MASTER);
	port_wait();
	port_outb(PORT_PIC2_DATA, PIC_OFFSET_SLAVE);
	port_wait();
	port_outb(PORT_PIC1_DATA, ICW3_IRQ2_HAS_SLAVE);
	port_wait();
	port_outb(PORT_PIC2_DATA, IRQ2_SLAVE);
	port_wait();
	port_outb(PORT_PIC1_DATA, ICW4_MODE_8086);
	port_wait();
	port_outb(PORT_PIC2_DATA, ICW4_MODE_8086);
	port_wait();
	port_outb(PORT_PIC1_DATA, 0xFF);
	port_wait();
	port_outb(PORT_PIC2_DATA, 0xFF);
	port_wait();
}

uint16_t pic_get_isr() {
	port_outb(PORT_PIC1_COMMAND, PIC_OCW3_READ_ISR);
	uint8_t master = port_inb(PORT_PIC1_COMMAND);
	port_outb(PORT_PIC2_COMMAND, PIC_OCW3_READ_ISR);
	uint8_t slave = port_inb(PORT_PIC2_COMMAND);
	return (uint16_t)((slave << 8) | master);
}

void pic_mask(uint8_t irq) {
	uint16_t port = (irq < 8) ? PORT_PIC1_DATA : PORT_PIC2_DATA;
	uint8_t mask = port_inb(port);
	mask |= (uint8_t)(1 << (irq & 7));
	port_outb(port, mask);
	port_wait();
}

void pic_unmask(uint8_t irq) {
	uint16_t port = (irq < 8) ? PORT_PIC1_DATA : PORT_PIC2_DATA;
	uint8_t mask = port_inb(port);
	mask &= (uint8_t)~(1 << (irq & 7));
	port_outb(port, mask);
	port_wait();
}
