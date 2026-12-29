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
- `int 0x80` syscalls: `read`, `write`, `exit`, `getpid`, `spawn`, `open`,
  `readdir`, `close`, `clear`.
- Ustar ramdisk loaded as the `initrd` Multiboot module, built from `rootfs/`
  and the user ELF programs, with regular files, directories, and synthesized
  parent directories. Program lookup checks the ramdisk first and falls back
  to boot modules.
- Ring-3 entry/exit with per-depth kernel stacks and nested synchronous
  `spawn`.
- User faults are isolated to the offending program (`128 + vector` exit code)
  and all address-space frames are freed when it exits.
- Ring-3 launcher/recovery shell (`korn>`) plus a ring-3 userspace shell
  (`ush`), with file-reading `cat`, `clear`, and directory-listing `ls`.

## Repository layout

```
include/
  abi/           shared kernel/userspace ABI
  arch/x86_64/   architecture interfaces (CPU, GDT, IDT, paging, drivers)
  kernel/        kernel interfaces (console, pmm, elf, module, ramdisk, shell, syscall)
  lib/           freestanding helpers (printf, string, bool, color)
  user/          userspace runtime interface
arch/x86_64/
  boot/          Multiboot2 header and 32/64-bit entry stubs
  cpu/           GDT/TSS, IDT/ISRs, ring-3 entry/exit
  drivers/       keyboard, PIC, PS/2, RTC, serial, VGA, port I/O
  mm/            paging and address spaces
kernel/          portable kernel core (main, shell, syscall, ramdisk, ELF, modules, pmm)
lib/             kernel libc implementation
rootfs/          files staged into the ramdisk (for example `etc/motd`)
user/
  lib/           crt0 and syscall wrappers
  bin/           demo ELF programs (hello, echo, cat, clear, fault, ls, ush)
  testmod.asm    ring-0 flat module test
targets/x86_64/  linker scripts and GRUB ISO tree
docs/            architecture notes, roadmap, syscall ABI reference
```

## Build

Requirements: `gcc`, `ld`, `nasm`, `tar`, `grub-mkrescue` (GRUB tools +
`xorriso`), and `qemu-system-x86_64` to run the image.

```sh
make build-x86_64
```

This builds the kernel at `dist/x86_64/kernel.bin`, builds the user ELF
programs and `testmod.bin`, stages `rootfs/` plus the user ELFs under `/bin`
into `dist/x86_64/initrd.tar` (ustar), copies the boot files into the GRUB ISO
tree, and produces `dist/x86_64/kernel.iso`.

Clean all build outputs and generated boot files:

```sh
make clean
```

## Run

```sh
qemu-system-x86_64 -cdrom dist/x86_64/kernel.iso -m 512M -serial stdio
```

The kernel initializes the ramdisk from the `initrd` module and then enters
the ring-0 shell at the `korn>` prompt. Output is mirrored to the serial
console, so `-serial stdio` (or `-serial file:serial.log` headless) shows all
kernel and user output.

Boot modules are declared in `targets/x86_64/iso/boot/grub/grub.cfg`:
`initrd` (the ustar ramdisk) and `testmod` (the ring-0 flat module). User
programs live under `/bin` in the ramdisk; no per-program boot modules are
needed.

## Shell commands

Kernel shell (`korn>`):

| Command | Description |
|---|---|
| `help` | List available commands |
| `clear` | Clear the VGA console |
| `echo <args...>` | Print arguments |
| `meminfo` | Show frame allocator and paging state |
| `progs` | List boot modules |
| `ls` | List ramdisk files and directories |
| `run <elf> [args...]` / `elf ...` | Resolve and run a ring-3 ELF with arguments |
| `ush` | Run the userspace shell |
| `runmod [name]` | Run a flat ring-0 test module (default `testmod`) |

Userspace shell (`ush>`):

- Builtins: `help`, `clear`, `exit` (also `quit`).
- Runs programs by ramdisk path or name, with boot-module fallback: `hello`,
  `echo`, `cat`, `clear`, `fault`, `ls`, `ush`.
- `cat <file>...` reads ramdisk files (for example `cat /etc/motd`).
- `ls [path]` lists the entries of a ramdisk directory (default `/`).
- Supports nested `ush` up to the spawn depth limit (4).

## Demo walkthrough

```text
ls
run echo one two three
run ush
ush> echo hi from ush
ush> cat /etc/motd
ush> hello
ush> fault
ush> exit
meminfo
```

Expected highlights:

- Kernel `ls` lists the ramdisk table, including `/`, `/bin`, `/etc`, and
  their entries.
- `run echo one two three` prints `one two three`.
- `ush> cat /etc/motd` prints the rootfs motd file.
- `fault` deliberately writes to NULL; the kernel reports the user fault and
  returns exit code `142` (`128 + 14`, page fault), leaving the shell alive.
- `ush` can spawn other programs and itself; `getpid` reports nesting depth.
- `meminfo` before and after demo runs should show the same free frame count.

## Documentation

- [docs/README.md](docs/README.md) — documentation index and repository status.
- [docs/boot.md](docs/boot.md) — boot sequence, entry stages, init order.
- [docs/memory.md](docs/memory.md) — virtual/physical layout, PMM, ramdisk
  storage, paging, and address spaces.
- [docs/syscalls.md](docs/syscalls.md) — syscall ABI, ramdisk file
  descriptors, user stack layout, and process model.
- [docs/roadmap.md](docs/roadmap.md) — completed milestones, M5 status,
  remaining gaps, and known risks.
