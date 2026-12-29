#pragma once

#include "abi/syscall.h"

#include <stdint.h>
struct InterruptFrame;

void syscall_dispatch(struct InterruptFrame *frame);
void fd_table_free(uint64_t depth);
