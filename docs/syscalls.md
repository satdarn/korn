# Syscall ABI and user process model

Korn user programs run at CPL3 in their own address space. They enter the
kernel through the DPL3 interrupt gate at vector `0x80` (`int 0x80`). Syscall
numbers are shared between kernel and userland through
`include/abi/syscall.h`; userspace wrappers live in `user/lib/lib.c`.

## Calling convention

| Register | Meaning |
|---|---|
| `rax` | Syscall number on entry, return value on exit |
| `rdi` | Argument 1 |
| `rsi` | Argument 2 |
| `rdx` | Argument 3 |
| `rcx`, `r11` | Clobbered by the interrupt/return path |

- Return values are signed `long` in `rax`; `-1` indicates an error.
- The syscall dispatcher is `syscall_dispatch()` in `kernel/syscall.c`.
- Unknown syscall numbers return `-1`.
- User code normally runs with `IF=0` (interrupts disabled). The only place
  interrupts are enabled is inside blocking console `read`, which uses
  `sti; hlt; cli` to wait for keyboard IRQs.

## Syscalls

| Number | Name | Signature | Behavior |
|---|---|---|---|
| 0 | `SYS_read` | `long read(int fd, void *buf, size_t len)` | Reads a canonical line from the keyboard into `buf`. Only `fd == 0` is supported. Echoes typed characters and handles backspace; stops after storing a newline or filling `len` bytes. Returns bytes read, or `-1` if `fd != 0`, `len == 0`, or `buf` is invalid. |
| 1 | `SYS_write` | `long write(int fd, const void *buf, size_t len)` | Writes `len` bytes to the console (serial + VGA). Only `fd == 1` is supported. Returns `len`, or `-1` if `fd != 1` or `buf` is invalid. |
| 2 | `SYS_exit` | `void exit(int code)` | Terminates the current user program and returns `code` to its parent (the shell or spawning program). Does not return. |
| 3 | `SYS_getpid` | `long getpid(void)` | Returns the current spawn nesting depth (`1` for a program launched by the kernel shell, `2` for a program spawned by `ush`, etc.). This is a depth identifier, not a unique process ID. |
| 4 | `SYS_spawn` | `long spawn(const char *name, char *const argv[])` | Synchronously loads and runs the boot module named `name` with the given argument vector. Returns the child's exit code, or `-1` on lookup/argument/loader error. |

### `spawn` details

- `name` is matched exactly against the Multiboot2 module command line in
  `grub.cfg` (e.g. `echo`, `ush`).
- `argv` is a NULL-terminated array of user pointers to NUL-terminated
  strings. At most 16 arguments are accepted; each string may be up to 127
  bytes including the terminator. Passing `argv == NULL` supplies only
  `argv[0] = name`.
- The child runs to completion before `spawn` returns. Nested spawning is
  supported up to depth 4 (`UM_MAX_DEPTH`); deeper requests return `-1`.
- Each child gets a fresh PML4 (kernel upper half shared), its own ELF
  mappings, its own user stack, and a per-depth 16 KiB kernel stack used for
  `TSS.RSP0`.

## User memory validation

`sys_write` and `sys_spawn` check that the requested user range lies below
`USER_TOP` and has present page mappings (`user_mem_ok()`). `sys_spawn`
copies strings out of user memory with `copy_user_string()`.

These checks are presence-only: they do not yet verify `PTE_USER`/write
permissions and cannot recover from a fault while copying. A future
`copy_from_user`/`copy_to_user` layer with exception fixup should replace
them.

## Initial user stack layout

The kernel maps 4 pages (16 KiB) ending at `USER_TOP`:

```text
0x00007FFFFFFFC000   user stack, 4 pages (16 KiB), grows down
0x00007FFFFFFFB000   guard page (unmapped)
0x0000800000000000   USER_TOP
```

At process entry, `rsp` (16-byte aligned) points to the standard initial
stack frame:

```text
rsp + 0                 argc (uint64_t)
rsp + 8                 argv[0]
...
rsp + 8 * argc          argv[argc - 1]
rsp + 8 * (argc + 1)    NULL (argv terminator)
rsp + 8 * (argc + 2)    NULL (envp terminator)
above                   argument string bytes
```

`user/lib/crt0.asm::_start` reads `argc` and `argv` from this frame, aligns
`rsp`, calls `main(argc, argv)`, and passes its return value to `SYS_exit`.
Programs are linked at `0x400000` (`targets/x86_64/user.ld`).

## Faults and exit codes

Exceptions from CPL3 are handled in `arch/x86_64/cpu/idt.c`. The kernel prints
the vector, error code, `rip`, `rsp`, and `cr2` (for page faults), then
terminates the user program via `usermode_exit(128 + vector)`. For example:

```text
fault: writing to NULL...

user fault: Page Fault vector=14 error=6
rip=0000000000400014 rsp=00007fffffffffb0
cr2=0000000000000000
run: fault returned 142
```

Because the program exits normally through the same unwind path as
`SYS_exit`, its parent address space is restored and all child frames are
freed.

## Known limitations

- No filesystem or file descriptors yet: only console `read`/`write`.
- No `fork`, `execve`, or `wait`; `spawn` is synchronous and nested.
- No timer preemption; ring-3 code runs with interrupts disabled except while
  blocked in `read`.
- No unique PIDs; `getpid` reports nesting depth.
- User copies are presence-checked but not fault-protected.
- Maximum `spawn` nesting is 4 and nested kernel stacks are a static `.bss`
  pool (`um_kstacks`).
