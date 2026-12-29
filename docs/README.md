# Korn docs

Rough notes on the current state of the kernel and the path to a userspace
shell. Everything here was derived from the source and from the linked
`dist/x86_64/kernel.bin` (see `readelf -lW`, `nm`), not from a spec.

- [boot.md](boot.md) — boot sequence from GRUB to `kernel_main`, page-table
  setup, init order, and the ramdisk module.
- [memory.md](memory.md) — virtual/physical layout, PMM and paging API,
  ramdisk storage, address spaces, how a program runs today.
- [syscalls.md](syscalls.md) — syscall ABI, file descriptors and ramdisk
  syscalls, initial user stack layout, fault and exit-code conventions, and
  the synchronous spawn model.
- [roadmap.md](roadmap.md) — gaps, target design (ring 3, syscalls, ELF),
  milestones M0–M6, M5 status, known bugs and risks.

Project overview and build/run instructions are in the top-level
[README.md](../README.md).

## Repository layout

```
include/
  abi/           shared kernel/userspace ABI (syscall numbers, future structs)
  arch/x86_64/   architecture interfaces (GDT, IDT, paging, CPU, drivers)
  kernel/        portable kernel interfaces (console, pmm, elf, module, ramdisk, shell)
  lib/           freestanding helpers (printf, string, bool, color)
  user/          userspace runtime interface (user.h)
arch/x86_64/
  boot/          Multiboot2 header and 32/64-bit entry stubs
  cpu/           GDT/TSS, IDT/ISRs, ring-3 entry/exit
  drivers/       keyboard, PIC, PS/2, PIT/RTC, serial, VGA, port I/O
  mm/            paging and address spaces
kernel/          portable kernel core (main, shell, syscall, ramdisk, ELF, modules, pmm)
lib/             kernel libc implementation
rootfs/          files packaged into the ramdisk (for example `etc/motd`)
user/
  lib/           crt0 and syscall wrappers
  bin/           demo ELF programs (hello, echo, cat, clear, fault, ls, ush)
  testmod.asm    ring-0 flat module test
targets/x86_64/  linker scripts and GRUB ISO tree
docs/
```

Addresses drift as the kernel grows. To refresh the symbol table:

```sh
make build-x86_64
readelf -lW dist/x86_64/kernel.bin
nm dist/x86_64/kernel.bin | sort
```

Status: ring-3 ELF programs in per-process address spaces with `int 0x80`
syscalls (`read`, `write`, `exit`, `getpid`, `spawn`, `open`, `readdir`,
`close`, `clear`), a ustar `initrd` ramdisk with synthesized directories and
ramdisk-first program resolution, a kernel launcher shell (`shell_run`), and
a userspace shell (`user/bin/ush.c`) that can spawn other ring-3 programs.
`cat` reads ramdisk files, `clear` clears the console, and `ls` lists ramdisk
directories. M5 is complete: ramdisk table edge cases are fixed, child fd
tables are freed on exit, directories are rejected by program lookup, and
the legacy per-program GRUB modules are gone. Next: real schedulable
processes (M6).
