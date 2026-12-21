# Roadmap: ELF-loaded userspace shell

Goal: load an ELF64 program into its own address space and run it at CPL3,
then grow that into a shell that spawns other programs.

## Current state

Works:

- Multiboot2 boot, long mode, higher-half kernel.
- Physical frame allocator over all available RAM.
- 4-level paging, direct map, `paging_new_address_space()`.
- GDT with user code/data selectors and a TSS.
- IDT (48 stubs), PIC, PS/2 keyboard, serial + VGA console.
- Ring-0 shell; flat ring-0 module runner.

Missing:

- ELF loader.
- Ring-3 entry and per-process `TSS.RSP0`.
- Syscalls (`int 0x80` gate not installed; `SYSCALL` MSRs not programmed).
- User fault recovery (all exceptions panic).
- Address-space teardown (leaks frames today).
- Deferred shell execution (currently runs inside the keyboard IRQ).
- Keyboard ring buffer / blocking `read`.
- User build toolchain and linker script.

## Gaps

| # | Missing piece | Blocks |
|---|---|---|
| 1 | ELF64 loader (`PT_LOAD`, BSS, perms) | loading real programs |
| 2 | Ring-3 entry (`iretq` + `TSS.RSP0`) | leaving CPL0 |
| 3 | `int 0x80` gate DPL3 + dispatcher | user output/exit |
| 4 | User fault handling | one bad pointer panics the kernel |
| 5 | Address-space teardown | leaks per run |
| 6 | Deferred shell execution | no blocking/scheduling |
| 7 | Per-process kernel stack | interrupts from ring 3 |
| 8 | Keyboard ring buffer + `read(0)` | interactive shell |
| 9 | Program source without a filesystem | boot modules first, ramdisk later |
| 10 | User toolchain + linker script | user code needs different flags |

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
/* src/intf/elf.h */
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
| 0 | `read` | fd, buf, n | fd 0 = keyboard ring buffer |
| 1 | `write` | fd, buf, n | fd 1 = console (`console_write`) |
| 2 | `exit` | code | `usermode_exit(code)` |
| 3 | `getpid` | | |
| 4 | `spawn` | path, argv | synchronous nested execution (first version) |
| 5 | `wait` | pid, *status | only with a scheduler |
| 6+ | `open/read/close` | | ramdisk, later |

`copy_from_user` / `copy_to_user`: check `ptr < USER_TOP`,
`ptr + len >= ptr`, `ptr + len <= USER_TOP`, then copy while the user CR3 is
active. Never dereference an unchecked user pointer.

## Milestones

### M0 — Visibility

- Add `meminfo` to `sh.c`: `pmm_total_frames()`, `pmm_free_frames()`,
  `pmm_max_phys()`, `paging_kernel_pml4()`, and `virt_to_phys` for
  `kernel_main`, `kernel_stack_top`, `PHYS_TO_VIRT(0xB8000)`.
- Optionally call `mb2_dump_mmap()` behind a shell command.
- Accept: values match `memory.md`.

### M1 — ELF loader, still ring 0

- `src/intf/elf.h`, `src/impl/kernel/elf.c` (picked up by the existing
  `src/impl/kernel/*.c` glob).
- `module_run_elf(name)`: find module → `paging_new_address_space()` →
  `elf_load()` → map stack → save kernel context → `paging_switch(new)` →
  trampoline sets `rsp` to the user stack and calls entry →
  `paging_switch(kernel)` → free.
- `src/user/hello.c` linked at `0x400000`; writes COM1 with `out` (legal at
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
  into a ring buffer; the `sh()` loop in `main` drains it.
- `src/user/lib`: `crt0` (`_start` → `main` → `exit`), syscall wrappers,
  `puts`, minimal `printf`, string helpers.
- `read(0)`: drain the keyboard buffer; if empty, `sti; hlt; cli` in the
  syscall handler until data arrives.
- `spawn(path, argv)`: nested execution.
- Accept: `run hello` works; a program can read a line and echo it.

### M4 — Userspace shell

- `src/user/sh.c`: prompt, line editing, builtins (`help`, `exit`), `spawn`
  for the rest.
- Add `echo.elf` as a boot module.
- Kernel shell gets `run sh`; later auto-spawn at boot.
- Accept: `run sh` → `korn$ ` → `echo hi` → child prints → prompt returns.

### M5 — Programs without boot-module names

- Build a `tar` (ustar) ramdisk as a module, parse it in the kernel, resolve
  names.
- `open/read/close`; add `ls` and `cat` ELFs.
- Accept: `ls` lists entries, `cat /etc/motd` works, no per-program `module2`
  lines.

### M6 — Real processes

- Process table, scheduler, timer preemption, `fork`/`execve`/`wait`,
  `SYSCALL`/`SYSRET` (`STAR`, `LSTAR`, `SFMASK`), FPU state, guard pages,
  demand paging, COW.

Design the syscall table and process struct now so Path A (synchronous spawn)
→ Path B (scheduler) is an implementation change, not an ABI change.

## Bugs and risks

1. **TSS IST array has the wrong width** — `gdt.c` declares `uint32_t ist[7]`;
   IST entries are 8 bytes. Following offsets (`reserved2`, `iomap_base`) are
   wrong and `tss.ist[0] = ...` overwrites two entries. Works today only
   because no gate uses an IST index. Fix before using IST1.
2. **Shell runs in IRQ context with `IF=0`** — `keyboard.c` → `sh.c` →
   `module.c`. Must be deferred before processes can block.
3. **Every exception panics** — `idt.c`. Ring-3 faults need a kill path.
4. **No address-space teardown** — add `paging_destroy_address_space()`;
   free only PML4 0–255.
5. **`map_page` can't remap or split** — refuses present leaves, cannot split
   2 MiB pages. Fine for fresh lower halves; document it.
6. **Only 48 IDT entries installed** — limit claims 256; unset vectors are
   non-present. Add `0x80` and a catch-all stub.
7. **RWX kernel and direct map** — boot PD entries are `0x83` (no NX);
   `extend_direct_map` only adds NX to new entries. W^X later.
8. **No `cld` on interrupt entry** — user can set `DF=1`; add `cld` in
   `isr_common`.
9. **`DS/ES` across privilege transitions** — set `0x1B` once in
   `usermode_enter`; do not reload to `0x10` in the ISR.
10. **Kernel heap slot is empty** — `PML4[257]` PDPT exists, nothing mapped.
    Static pools are fine until `kmalloc` is needed.
11. **`testmod` relies on port I/O** — ring 3 cannot; user output must be
    syscalls.
12. **Upper-half PML4 slots are copied at creation** — create all kernel
    slots in `paging_init` before any process exists.
13. **Shared upper-half tables are global** — use distinct ranges for
    per-process kernel stacks; never free shared tables.
14. **`pmm_free_frame` has no refcount** — freeing a shared table corrupts
    every process.
15. **No FPU/SSE management** — fine for Path A; Path B needs `fxsave`.
16. **`-mcmodel=kernel` is global** — user code needs
    `-mcmodel=small -fno-pic -fno-pie -nostdlib -static` and its own linker
    script.
