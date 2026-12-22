#pragma once

#include <stdint.h>

uint64_t usermode_enter(uint64_t entry, uint64_t user_rsp, uint64_t kstack_top, uint64_t rflags);
void usermode_exit(uint64_t code) __attribute__((noreturn));
uint64_t usermode_depth(void);


