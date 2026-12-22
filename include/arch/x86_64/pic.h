#pragma once
#include <stdint.h>

void pic_remap();
void pic_eoi_master();
void pic_eoi_slave();
void pic_mask(uint8_t irq);
void pic_unmask(uint8_t irq);
uint16_t pic_get_isr();
