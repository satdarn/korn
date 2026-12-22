#pragma once

/* Run a Multiboot2 module as a flat binary in ring 0. */
int module_run_flat(const char *name);
/* Run a Multiboot2 ELF64 module in ring 3 with argv. Returns exit code or -1. */
int module_run_elf(const char *name, int argc, const char *const argv[]);
/* Print the Multiboot2 module names. */
void module_list(void);
