# Roadmap: ELF-loaded userspace shell

Goal: load an ELF64 program into its own address space and run it at CPL3,
then grow that into a shell that spawns other programs.

## Current state

Milestones M0–M5 are implemented:

- Multiboot2 boot, long mode, higher-half kernel.
- Physical frame allocator, 4-level paging, direct map, address-space
  creation and teardown.
- GDT/TSS, IDT with DPL3 `int 0x80` gate, PIC, keyboard ring buffer, serial +
  VGA console.
- ELF64 `ET_EXEC` loader with W^X `PT_LOAD` mapping, per-process address
  spaces, 4-page user stacks with `argc`/`argv`.
- Ring-3 entry/exit with per-depth kernel stacks and synchronous nested
  `spawn`.
- Syscalls: `read`, `write`, `exit`, `getpid`, `spawn`, `open`, `readdir`,
  `close`, `clear`.
- User fault isolation (`exit` code `128 + vector`), no frame leaks.
- Deferred kernel launcher shell (`shell_run`), user runtime (`crt0` + lib),
  and a ring-3 shell (`ush`) with demo programs.
- Ustar ramdisk built as `dist/x86_64/initrd.tar` from `rootfs/` plus the
  userspace ELFs under `/bin`, loaded as the `initrd` Multiboot module and
  parsed into a static flat table (`RAMDISK_MAX_FILE = 64`) with regular
  files, explicit directories, and synthesized parent directories.
- Ramdisk syscalls and a per-depth fd table (`FD_MAX = 16`, dynamic fds 3–15),
  plus ramdisk-first program resolution with Multiboot module fallback.
- Userspace `cat` reads ramdisk files, `clear` clears the console, and
  `ls [path]` lists ramdisk directories.
- Ramdisk table construction hardened (bounds/capacity checks, duplicate
  rejection, path normalization, cleanup on error), child fd tables freed on
  return, directory entries rejected by program lookup, and per-program
  `module2` boot modules removed.

Still missing:

- Real schedulable processes: timer IRQ, preemption, process table,
  `fork`/`execve`/`wait`.
- `SYSCALL`/`SYSRET` (currently `int 0x80`).
- Fault-safe `copy_from_user`/`copy_to_user` for bad user pointers.

## Gaps

| # | Missing piece | Blocks |
|---|---|---|
| 1 | Auto-launch userspace shell at boot | usable shell without `run ush` |
| 3 | Process table + timer preemption | background jobs, `wait`, `fork` |
| 4 | Per-process fd table lifecycle | multiple open files / inheritance / pipes later |
| 5 | Fault-safe user copies | returning `EFAULT` instead of panicking |
| 6 | Kernel heap | dynamic process/stack structures |
| 7 | `SYSCALL`/`SYSRET` | faster syscall path (ABI unchanged) |

## Target design

### Ring-3 transition

Selectors already exist: `0x08` kernel code, `0x10` kernel data, `0x1B` user
data, `0x23` user code, `0x28` TSS. `STAR[63:48] = 0x10` gives `SYSRET`
CS=`0x23`, SS=`0x1B`, so `SYSCALL` can replace `int 0x80` later without an ABI
change.

```asm
global usermode_enter
; uint64_t usermode_enter(uint64_t rip, uint64_t rsp);
usermode_enter:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    mov [current_kernel_rsp], rsp   ; per-process save slot
    mov ax, 0x1B                    ; user data
    mov ds, ax
    mov es, ax
    push qword 0x1B                 ; SS
    push rsi                        ; RSP
    push qword 0x202                ; RFLAGS: IF=1, reserved bit 1
    push qword 0x23                 ; CS
    push rdi                        ; RIP
    iretq
```

- Call `tss_set_rsp0(proc->kstack_top)` immediately before this.
- Do not reload `ds/es` to kernel selectors in the ISR. In long mode they are
  ignored for addressing, and reloading to `0x10` would leave ring 3 with a
  DPL0 data selector on return.
- On the privilege change the CPU sets `SS=0`; the old user `SS` is pushed on
  the kernel stack and restored by `iretq`. `struct InterruptFrame` already
  models this.

### Exit / fault return without a scheduler

`exit()` and fatal user faults should long-jump back to the caller of
`usermode_enter` instead of returning through the IRQ frame:

```asm
global usermode_exit
; void usermode_exit(uint64_t code);  -- does not return to user
usermode_exit:
    mov rsp, [current_kernel_rsp]
    mov rax, rdi
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret
```

The nested IRQ stack is abandoned. `IF` is still 0 from the interrupt gate,
so `sti` before returning to the kernel caller.

This composes: a user shell calling a synchronous `spawn()` causes a nested
`usermode_enter` on a fresh kernel stack. When the child exits,
`usermode_exit` returns into the parent's `spawn`, which returns to the
parent's syscall frame and `iretq`s back to the parent. No scheduler or
context-switch code needed for the first shell.

### ELF loader contract

```c
/* include/elf.h */
struct Elf64_Ehdr;
struct Elf64_Phdr;

int elf_load(uint64_t pml4, const void *image, size_t size,
             uint64_t *entry, uint64_t *image_end);
```

Rules:

- Validate `EI_MAG`, `EI_CLASS=2`, `EI_DATA=1`, `e_machine=EM_X86_64`,
  `e_type=ET_EXEC` (start with `ET_EXEC`, `ET_DYN` later).
- Check `e_phentsize == sizeof(Elf64_Phdr)` and `e_phoff + e_phnum * e_phentsize <= size`.
- For each `PT_LOAD` with `p_memsz > 0`:
  - require `p_vaddr + p_memsz <= USER_TOP` and no overflow;
  - round `[p_vaddr, p_vaddr + p_memsz)` to pages;
  - allocate and zero one frame per page, copy file bytes from
    `PHYS_TO_VIRT(module_phys) + p_offset + delta`;
  - map with `PTE_USER | PTE_PRESENT | (PF_W ? PTE_WRITABLE : 0) | (PF_X ? 0 : PTE_NX)`.
- Frames are filled through the direct map, which is ring-0 RW regardless of
  the final user permissions. This gives W^X for free.
- Handle two segments sharing a page (merge or reject). With
  `-z max-page-size=0x1000` and a page-aligned script this should not happen.
- Map the user stack separately (4 pages, `PTE_USER|PTE_WRITABLE|PTE_NX`) and
  build the initial stack:
  ```
  [rsp]      argc
  [rsp+8]    argv[0..argc-1]
  [rsp+8+8n] NULL
  ```
  Keep `rsp` 16-byte aligned.

`map_page` refusing to overwrite a present leaf means an odd/overlapping ELF
errors out instead of silently remapping.

### Syscall ABI

Linux-compatible: `rax` = number, args in `rdi, rsi, rdx, r10, r8, r9`,
return in `rax` (negative errno). `int 0x80` first; IDT entry must be
`present | DPL3 | interrupt gate` = `0xEE`, selector `0x08`.

| # | name | args | notes |
|---|---|---|---|
| 0 | `read` | fd, buf, n | fd 0 = keyboard ring buffer; ramdisk file fds >= 3 |
| 1 | `write` | fd, buf, n | fd 1 = console (`console_write`) |
| 2 | `exit` | code | `usermode_exit(code)` |
| 3 | `getpid` | | spawn nesting depth for now |
| 4 | `spawn` | path, argv | synchronous nested execution; ramdisk then boot-module lookup |
| 5 | `open` | path, flags | flags must be 0; ramdisk file/directory -> fd >= 3 |
| 6 | `readdir` | fd, buf, n | directory fd; NUL-terminated direct child name; returns length, 0 at EOF, `-1` on error |
| 7 | `close` | fd | close dynamic ramdisk fd |
| 8 | `clear` | | clear VGA console |

A future `wait` syscall is still unallocated. All current errors return `-1`;
distinct negative errno values are not implemented yet.

`copy_from_user` / `copy_to_user`: check `ptr < USER_TOP`,
`ptr + len >= ptr`, `ptr + len <= USER_TOP`, then copy while the user CR3 is
active. Never dereference an unchecked user pointer.

## Milestones

### M0 — Visibility

- Add `meminfo` to `shell.c`: `pmm_total_frames()`, `pmm_free_frames()`,
  `pmm_max_phys()`, `paging_kernel_pml4()`, and `virt_to_phys` for
  `kernel_main`, `kernel_stack_top`, `PHYS_TO_VIRT(0xB8000)`.
- Optionally call `mb2_dump_mmap()` behind a shell command.
- Accept: values match `memory.md`.

### M1 — ELF loader, still ring 0

- `include/elf.h`, `kernel/elf.c` (picked up by the existing
  `kernel/*.c` glob).
- `module_run_elf(name)`: find module → `paging_new_address_space()` →
  `elf_load()` → map stack → save kernel context → `paging_switch(new)` →
  trampoline sets `rsp` to the user stack and calls entry →
  `paging_switch(kernel)` → free.
- `user/bin/hello.c` linked at `0x400000`; writes COM1 with `out` (legal at
  CPL0) and returns `42`.
- Add Makefile rules and `module2 /boot/hello.elf hello` to `grub.cfg`.
- Accept: ELF runs in a new address space, marker appears, return value is
  printed, bad ELF errors cleanly.

### M2 — Ring 3 + `write`/`exit`

- Fix the TSS layout (see risks), set `TSS.RSP0`, add `IDT[0x80]` with `0xEE`,
  route vector 128 in `interrupt_handler`.
- Add `usermode_enter` / `usermode_exit`, per-process kernel stack.
- `syscall.c`: `write` (copy_from_user + `console_write`), `exit` (long-jump),
  `getpid`.
- `hello.c` uses `int 0x80`, then `exit(0)`.
- Accept: `hello from ring3`; `exit` returns to the kernel shell; process
  frames and lower-half page tables are freed; a null deref kills only the
  process.

### M3 — Deferred shell + user runtime

- Stop executing commands in the keyboard IRQ. `keyboard.c` pushes events
  into a ring buffer; the `shell_run()` loop in `main` drains it.
- `user/lib`: `crt0` (`_start` → `main` → `exit`), syscall wrappers,
  `puts`, minimal `printf`, string helpers.
- `read(0)`: drain the keyboard buffer; if empty, `sti; hlt; cli` in the
  syscall handler until data arrives.
- `spawn(path, argv)`: nested execution.
- Accept: `run hello` works; a program can read a line and echo it.

### M4 — Userspace shell

- `user/bin/ush.c`: prompt, line editing, builtins (`help`, `exit`), `spawn`
  for the rest.
- Add `echo.elf` as a boot module.
- Kernel shell gets `run sh`; later auto-spawn at boot.
- Accept: `run sh` → `korn$ ` → `echo hi` → child prints → prompt returns.

### M5 — Programs without boot-module names (complete)

- Build `dist/x86_64/initrd.tar` as a ustar archive from `rootfs/` plus the
  userspace ELFs under `/bin`, load it as the `initrd` Multiboot module, and
  parse it in the kernel (`kernel/ramdisk.c`, `include/kernel/ramdisk.h`).
- Store regular files (`'0'`) and directories (`'5'`) in a flat table,
  synthesize parent directories, and register `/`. Paths are normalized
  consistently, entries are deduplicated, capacity/bounds checks are enforced,
  and a failed parse clears the partial table.
- Implement `open`/`read`/`readdir`/`close`/`clear` syscalls and user
  wrappers, with dynamic fds in a per-depth table (`FD_MAX = 16`).
- Resolve programs ramdisk-first (`name`, `/bin/name`, `/name`) with
  Multiboot module fallback, skipping directory entries; free the child fd
  table on return from `usermode_enter()`.
- Implement `cat` file reading, `clear`, and `ls [path]`.
- Keep only `initrd` and `testmod` as boot modules; user ELFs are no longer
  staged into the ISO tree as boot modules.

Acceptance: `ls` lists entries, `cat /etc/motd` works, no per-program
`module2` lines.

### M6 — Real processes

- Process table, scheduler, timer preemption, `fork`/`execve`/`wait`,
  `SYSCALL`/`SYSRET` (`STAR`, `LSTAR`, `SFMASK`), FPU state, guard pages,
  demand paging, COW.

Design the syscall table and process struct now so Path A (synchronous spawn)
→ Path B (scheduler) is an implementation change, not an ABI change.

## Bugs and risks

Resolved during M2–M4:

- TSS IST entries are 64-bit; shell execution was moved out of IRQ context;
  user faults no longer panic; address-space teardown frees lower-half frames
  and tables; `cld` is executed in `isr_common`; user code has its own
  compiler flags and linker script.

Remaining:

1. **`map_page` can't remap or split** — refuses present leaves, cannot split
   2 MiB pages. Fine for fresh lower halves; document it.
2. **Only 48 IDT stubs plus syscall** — unset vectors are non-present; a
   catch-all stub would make stray faults easier to diagnose.
3. **RWX kernel and direct map** — boot PD entries are `0x83` (no NX);
   `extend_direct_map` only adds NX to new entries. W^X later.
4. **`DS/ES` across privilege transitions** — set `0x1B` once in
   `usermode_enter`; do not reload to `0x10` in the ISR.
5. **Kernel heap slot is empty** — `PML4[257]` PDPT exists, nothing mapped.
   Static pools are fine until `kmalloc` is needed.
6. **Static kernel-stack pool** — `um_kstacks[4]` in `.bss` caps nested
   `spawn` depth; replace with per-process stacks once a process table exists.
7. **Upper-half PML4 slots are copied at creation** — create all kernel
   slots in `paging_init` before any process exists.
8. **Shared upper-half tables are global** — never free shared tables.
9. **`pmm_free_frame` has no refcount** — freeing a shared table corrupts
   every process.
10. **No FPU/SSE management** — fine for Path A; Path B needs `fxsave`.
11. **User pointer checks are presence-only** — `syscall.c` checks page
    presence but not writable/user permissions and has no fault fixup;
    promote to `copy_from_user` / `copy_to_user` before exposing more syscalls.
12. **Keyboard queue drops on overflow** — 64 events silently discarded if
    the consumer is too slow.
13. **Synchronous spawn runs ring 3 with `IF=0`** — interrupts are only
    enabled while waiting in `read(0)`; timer preemption comes with M6.

Resolved during M5:

- Ramdisk table construction: parent synthesis no longer overwrites file
  slots, bounds/capacity checks are in place, directory paths are normalized,
  and parse errors clear the partial table.
- Child fd tables are freed when a child returns from `usermode_enter()`.
- Program lookup rejects directory entries.
- `ls` is implemented using `open`/`readdir`/`close`.
- Legacy per-program boot modules are removed from `grub.cfg` and the
  Makefile; only `initrd` and `testmod` remain.
- `ramdisk_init()` failure is reported by `kernel_main`; file reads accept
  `len == 0` and validate only the clamped copy range.
