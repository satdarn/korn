# Korn

Korn is a small hobby operating system for x86_64. It boots via Multiboot2,
runs a higher-half kernel in long mode, and can load ELF64 programs into their
own ring-3 address spaces and run them as userland processes.

## Features

- Multiboot2 boot through GRUB, 32-bit to 64-bit higher-half entry.
- Physical frame allocator over available RAM.
- 4-level paging with direct map, per-process address spaces, and teardown.
- GDT/TSS, IDT, PIC, PS/2 keyboard, serial + VGA console.
- ELF64 `ET_EXEC` loader with `PT_LOAD` mapping, `W^X` permissions, BSS
  zeroing, and per-process 4-page user stacks.
- `int 0x80` syscalls: `read`, `write`, `exit`, `getpid`, `spawn`.
- Ring-3 entry/exit with per-depth kernel stacks and nested synchronous
  `spawn`.
- User faults are isolated to the offending program (`128 + vector` exit code)
  and all address-space frames are freed when it exits.
- Ring-0 launcher/recovery shell (`korn>`) plus a ring-3 userspace shell
  (`ush`).

## Repository layout

```
include/
  abi/           shared kernel/userspace ABI
  arch/x86_64/   architecture interfaces (CPU, GDT, IDT, paging, drivers)
  kernel/        kernel interfaces (console, pmm, elf, module, shell, syscall)
  lib/           freestanding helpers (printf, string, bool, color)
  user/          userspace runtime interface
arch/x86_64/
  boot/          Multiboot2 header and 32/64-bit entry stubs
  cpu/           GDT/TSS, IDT/ISRs, ring-3 entry/exit
  drivers/       keyboard, PIC, PS/2, RTC, serial, VGA, port I/O
  mm/            paging and address spaces
kernel/          portable kernel core (main, shell, syscall, ELF, modules, pmm)
lib/             kernel libc implementation
user/
  lib/           crt0 and syscall wrappers
  bin/           demo ELF programs
  testmod.asm    ring-0 flat module test
targets/x86_64/  linker scripts and GRUB ISO tree
docs/            architecture notes, roadmap, syscall ABI reference
```

## Build

Requirements: `gcc`, `ld`, `nasm`, `grub-mkrescue` (GRUB tools + `xorriso`),
and `qemu-system-x86_64` to run the image.

```sh
make build-x86_64
```

This builds the kernel at `dist/x86_64/kernel.bin`, builds the user ELF
programs and `testmod.bin`, copies them into the GRUB ISO tree, and produces
`dist/x86_64/kernel.iso`.

Clean all build outputs and generated boot modules:

```sh
make clean
```

## Run

```sh
qemu-system-x86_64 -cdrom dist/x86_64/kernel.iso -m 512M -serial stdio
```

The kernel runs a boot-time `hello` smoke test and then enters the ring-0
shell at the `korn>` prompt. Output is mirrored to the serial console, so
`-serial stdio` (or `-serial file:serial.log` headless) shows all kernel and
user output.

Boot modules are declared in `targets/x86_64/iso/boot/grub/grub.cfg`:
`testmod`, `hello`, `echo`, `cat`, `fault`, and `ush`.

## Shell commands

Kernel shell (`korn>`):

| Command | Description |
|---|---|
| `help` | List available commands |
| `clear` | Clear the VGA console |
| `echo <args...>` | Print arguments |
| `meminfo` | Show frame allocator and paging state |
| `progs` / `ls` | List boot modules |
| `run <elf> [args...]` / `elf ...` | Load and run a ring-3 ELF with arguments |
| `ush` | Run the userspace shell |
| `runmod [name]` | Run a flat ring-0 test module (default `testmod`) |

Userspace shell (`ush>`):

- Builtins: `help`, `exit` (also `quit`).
- Runs programs by boot-module name: `hello`, `echo`, `cat`, `fault`, `ush`.
- Supports nested `ush` up to the spawn depth limit (4).

## Demo walkthrough

```text
progs
run echo one two three
run ush
ush> echo hi from ush
ush> hello
ush> fault
ush> exit
run cat
hello cat
quit
meminfo
```

Expected highlights:

- `run echo one two three` prints `one two three`.
- `fault` deliberately writes to NULL; the kernel reports the user fault and
  returns exit code `142` (`128 + 14`, page fault), leaving the shell alive.
- `ush` can spawn other programs and itself; `getpid` reports nesting depth.
- `meminfo` before and after demo runs should show the same free frame count.

## Documentation

- [docs/README.md](docs/README.md) — documentation index and repository status.
- [docs/boot.md](docs/boot.md) — boot sequence, entry stages, init order.
- [docs/memory.md](docs/memory.md) — virtual/physical layout, PMM, paging, and
  address spaces.
- [docs/syscalls.md](docs/syscalls.md) — syscall ABI, user stack layout, and
  process model.
- [docs/roadmap.md](docs/roadmap.md) — completed milestones, remaining gaps,
  and known risks.
