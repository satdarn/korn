#pragma once

#define MODULE_EXEC_BASE (KERNEL_HEAP_BASE + 0x100000ULL)
#define MODULE_MAX_PAGES 16
#define MODULE_MAX_SIZE (FRAME_SIZE * MODULE_MAX_PAGES)

#define ELF_MODULE_MAX_SIZE (8ULL * 1024 * 1024)
#define USER_STACK_PAGES 4
#define ARG_MAX 16
#define ARG_LEN_MAX 128
#define UM_MAX_DEPTH 4
#define UM_KSTACK_SIZE (FRAME_SIZE * 4)

/* Run a Multiboot2 module as a flat binary in ring 0. */
int module_run_flat(const char *name);
/* Run a Multiboot2 ELF64 module in ring 3 with argv. Returns exit code or -1. */
int module_run_elf(const char *name, int argc, const char *const argv[]);
/* Print the Multiboot2 module names. */
void module_list(void);
