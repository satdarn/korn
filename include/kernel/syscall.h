#pragma once

#include "abi/syscall.h"

struct InterruptFrame;

void syscall_dispatch(struct InterruptFrame *frame);
