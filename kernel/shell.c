#include <stdint.h>
#include <stddef.h>
#include "kernel/console.h"
#include "arch/x86_64/keyboard.h"
#include "lib/stdio.h"
#include "lib/string.h"
#include "kernel/module.h"
#include "arch/x86_64/paging.h"
#include "kernel/pmm.h"
#include "kernel/ramdisk.h"

#define LINE_MAX 74
#define MAX_ARGS 12

static char line_buffer[LINE_MAX];
static size_t cursor = 0;
static char *prompt = "korn>";

static void reset_line(void) {
	memset(line_buffer, 0, LINE_MAX);
	cursor = 0;
}

static size_t line_len(void) {
	return strlen(line_buffer);
}

static void redraw_line(void) {
	size_t len = line_len();
	console_clear_line();
	console_write(prompt);
	console_write(line_buffer);
	if (len > cursor) {
		console_cursor_move(-(int)(len - cursor));
	}
}

static int split_args(char *line, char *argv[], int max) {
	int argc = 0;
	char *p = line;
	while (*p != '\0' && argc < max) {
		while (*p == ' ' || *p == '\t') {
			p++;
		}
		if (*p == '\0') {
			break;
		}
		argv[argc++] = p;
		while (*p != '\0' && *p != ' ' && *p != '\t') {
			p++;
		}
		if (*p != '\0') {
			*p++ = '\0';
		}
	}
	return argc;
}

static void meminfo(void) {
	printf("total frames: %zu\n", pmm_total_frames());
	printf("total free frames: %zu\n", pmm_free_frames());
	printf("max physical: %zu\n", pmm_max_phys());
	printf("paging kernel pml4: 0x%x\n", paging_kernel_pml4());
	printf("paging current pml4: 0x%x\n", paging_current_pml4());
}

static void run_elf_command(const char *name, int argc, char *argv[]) {
	const char *const *args = (const char *const *)argv;
	int ret = module_run_elf(name, argc, args);
	if (ret >= 0) {
		printf("run: %s returned %d\n", name, ret);
	} else {
		printf("run: %s failed\n", name);
	}
}

static void run_command(char *line) {
	char *argv[MAX_ARGS];
	int argc = split_args(line, argv, MAX_ARGS);
	if (argc == 0) {
		return;
	}

	if (strcmp(argv[0], "help") == 0) {
		printf("commands: help, clear, echo, meminfo, progs, run <elf> [args...], ush, runmod [name]\n");
	} else if (strcmp(argv[0], "clear") == 0) {
		console_clear();
	} else if (strcmp(argv[0], "progs") == 0) {
		module_list();
	} else if (strcmp(argv[0], "ls") == 0) {
		printf("ramdisk:\n");
		for (uint64_t i = 0; i < ramdisk_count(); i++) {
			struct ramdisk_file *file = ramdisk_entry(i);
			printf("%s (%lu bytes)\n",
				   file->path,
				   (unsigned long)file->size);
		}
	} else if (strcmp(argv[0], "run") == 0 || strcmp(argv[0], "elf") == 0) {
		if (argc < 2) {
			printf("usage: %s <elf> [args...]\n", argv[0]);
		} else {
			run_elf_command(argv[1], argc - 1, &argv[1]);
		}
	} else if (strcmp(argv[0], "ush") == 0) {
		char *ush_args[1] = { "ush" };
		run_elf_command("ush", 1, ush_args);
	} else if (strcmp(argv[0], "runmod") == 0) {
		const char *name = argc >= 2 ? argv[1] : "testmod";
		if (module_run_flat(name) == 0) {
			printf("runmod: %s returned\n", name);
		} else {
			printf("runmod: %s failed\n", name);
		}
	} else if (strcmp(argv[0], "meminfo") == 0) {
		meminfo();
	} else if (strcmp(argv[0], "echo") == 0) {
		for (int i = 1; i < argc; i++) {
			if (i > 1) {
				console_putc(' ');
			}
			console_write(argv[i]);
		}
		console_putc('\n');
	} else {
		printf("unknown command: %s\n", argv[0]);
	}
}

static void handle_extended(struct KeyboardEvent event) {
	switch (event.code) {
	case KEY_CODE_EXT_LEFT:
		if (cursor > 0) {
			cursor--;
			console_cursor_move(-1);
		}
		break;
	case KEY_CODE_EXT_RIGHT:
		if (cursor < line_len()) {
			cursor++;
			console_cursor_move(1);
		}
		break;
	case KEY_CODE_EXT_HOME:
		if (cursor > 0) {
			console_cursor_move(-(int)cursor);
			cursor = 0;
		}
		break;
	case KEY_CODE_EXT_END: {
		size_t len = line_len();
		if (cursor < len) {
			console_cursor_move((int)(len - cursor));
			cursor = len;
		}
		break;
	}
	case KEY_CODE_EXT_DELETE: {
		size_t len = line_len();
		if (cursor < len) {
			memmove(&line_buffer[cursor], &line_buffer[cursor + 1], len - cursor); /* includes NUL */
			redraw_line();
		}
		break;
	}
	default:
		break;
	}
}

static void handle_event(struct KeyboardEvent event) {
	if (event.type != KEYBOARD_EVENT_TYPE_DOWN || event.repeat) {
		return;
	}
	if (event.extended) {
		handle_extended(event);
		return;
	}
	if ((event.modifiers & KEYBOARD_MODIFIER_CTRL) && event.code == KEY_CODE_L) {
		console_clear();
		redraw_line();
		return;
	}
	if (event.code == KEY_CODE_ENTER) {
		console_putc('\n');
		line_buffer[cursor] = '\0';
		run_command(line_buffer);
		reset_line();
		console_write(prompt);
		return;
	}
	if (event.code == KEY_CODE_BACKSPACE) {
		if (cursor > 0) {
			size_t len = line_len();
			memmove(&line_buffer[cursor - 1], &line_buffer[cursor], len - cursor + 1);
			cursor--;
			redraw_line();
		}
		return;
	}
	if (event.ascii != '\0' && !(event.modifiers & KEYBOARD_MODIFIER_CTRL)) {
		size_t len = line_len();
		if (len + 1 < LINE_MAX) {
			memmove(&line_buffer[cursor + 1], &line_buffer[cursor], len - cursor + 1);
			line_buffer[cursor++] = event.ascii;
			redraw_line();
		}
	}
}

void shell_run(void) {
	reset_line();
	console_write(prompt);
	for (;;) {
		struct KeyboardEvent event;
		keyboard_wait_event(&event);
		handle_event(event);
	}
}
