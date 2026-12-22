#include <stdint.h>
#include <stddef.h>
#include "lib/bool.h"
#include "kernel/syscall.h"
#include "arch/x86_64/usermode.h"
#include "arch/x86_64/keyboard.h"
#include "kernel/module.h"
#include "kernel/pmm.h"
#include "lib/string.h"
#include "arch/x86_64/idt.h"
#include "arch/x86_64/memlayout.h"
#include "arch/x86_64/paging.h"
#include "kernel/console.h"

#define SPAWN_ARG_MAX 16
#define SPAWN_ARG_LEN 128

static char spawn_name[SPAWN_ARG_LEN];
static char spawn_args[SPAWN_ARG_MAX][SPAWN_ARG_LEN];
static const char *spawn_argv[SPAWN_ARG_MAX];

static bool user_mem_ok(uint64_t addr, uint64_t len) {
	if (addr >= USER_TOP || len > USER_TOP - addr) {
		return false;
	}
	uint64_t pml4 = paging_current_pml4();
	uint64_t end = addr + len;
	for (uint64_t page = addr & ~0xFFFULL; page < end; page += FRAME_SIZE) {
		uint64_t phys;
		if (virt_to_phys(pml4, page, &phys) != 0) {
			return false;
		}
	}
	return true;
}

static int copy_user_string(uint64_t uaddr, char *dst, size_t max) {
	if (uaddr == 0 || uaddr >= USER_TOP) {
		return -1;
	}
	for (size_t i = 0; i < max - 1; i++) {
		uint64_t a = uaddr + i;
		if (a >= USER_TOP) {
			return -1;
		}
		if ((i == 0 || (a & 0xFFFULL) == 0) && !user_mem_ok(a, 1)) {
			return -1;
		}
		char c = *(const char *)a;
		dst[i] = c;
		if (c == '\0') {
			return 0;
		}
	}
	return -1;
}

static long sys_write(uint64_t fd, uint64_t buf, uint64_t len) {
	if (fd != 1 || !user_mem_ok(buf, len)) {
		return -1;
	}
	const char *p = (const char *)buf;
	for (uint64_t i = 0; i < len; i++) {
		console_putc(p[i]);
	}
	return (long)len;
}

static long sys_read(uint64_t fd, uint64_t buf, uint64_t len) {
	if (fd != 0 || len == 0 || !user_mem_ok(buf, len)) {
		return -1;
	}
	char *p = (char *)buf;
	uint64_t i = 0;
	while (i < len) {
		struct KeyboardEvent event;
		keyboard_wait_event(&event);
		if (event.type != KEYBOARD_EVENT_TYPE_DOWN || event.repeat) {
			continue;
		}
		if (event.extended) {
			continue;
		}
		if (event.code == KEY_CODE_ENTER) {
			console_putc('\n');
			p[i++] = '\n';
			break;
		}
		if (event.code == KEY_CODE_BACKSPACE) {
			if (i > 0) {
				i--;
				console_putc('\b');
			}
			continue;
		}
		if (event.modifiers & KEYBOARD_MODIFIER_CTRL) {
			continue;
		}
		if (event.ascii != '\0') {
			p[i++] = event.ascii;
			console_putc(event.ascii);
		}
	}
	return (long)i;
}

static long sys_spawn(uint64_t name_ptr, uint64_t argv_ptr) {
	if (copy_user_string(name_ptr, spawn_name, sizeof(spawn_name)) != 0) {
		return -1;
	}
	int argc = 0;
	if (argv_ptr != 0) {
		bool terminated = false;
		for (int i = 0; i < SPAWN_ARG_MAX; i++) {
			uint64_t slot = argv_ptr + (uint64_t)i * sizeof(uint64_t);
			if (!user_mem_ok(slot, sizeof(uint64_t))) {
				return -1;
			}
			uint64_t arg_ptr = 0;
			memcpy(&arg_ptr, (const void *)slot, sizeof(arg_ptr));
			if (arg_ptr == 0) {
				terminated = true;
				break;
			}
			if (copy_user_string(arg_ptr, spawn_args[i], SPAWN_ARG_LEN) != 0) {
				return -1;
			}
			spawn_argv[i] = spawn_args[i];
			argc++;
		}
		if (!terminated) {
			return -1;
		}
	}
	return module_run_elf(spawn_name, argc, argc > 0 ? spawn_argv : NULL);
}

void syscall_dispatch(struct InterruptFrame *frame) {
	switch (frame->rax) {
	case SYS_read:
		frame->rax = (uint64_t)sys_read(frame->rdi, frame->rsi, frame->rdx);
		break;
	case SYS_write:
		frame->rax = (uint64_t)sys_write(frame->rdi, frame->rsi, frame->rdx);
		break;
	case SYS_exit:
		usermode_exit(frame->rdi);
		break;
	case SYS_getpid:
		frame->rax = usermode_depth();
		break;
	case SYS_spawn:
		frame->rax = (uint64_t)sys_spawn(frame->rdi, frame->rsi);
		break;
	default:
		frame->rax = (uint64_t)-1;
		break;
	}
}
