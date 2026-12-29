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
| 0 | `SYS_read` | `long read(int fd, void *buf, size_t len)` | `fd == 0` reads a canonical line from the keyboard into `buf`, echoing typed characters and handling backspace; stops after storing a newline or filling `len` bytes. `fd >= 3` reads up to `len` bytes from an open ramdisk file at its current offset, returning `0` at EOF. Returns bytes read, or `-1` for an invalid/closed/static-for-read fd or an invalid buffer. `len == 0` returns `0`. |
| 1 | `SYS_write` | `long write(int fd, const void *buf, size_t len)` | Writes `len` bytes to the console (serial + VGA). Only `fd == 1` is supported. Returns `len`, or `-1` if `fd != 1` or `buf` is invalid. |
| 2 | `SYS_exit` | `void exit(int code)` | Terminates the current user program and returns `code` to its parent (the shell or spawning program). Does not return. |
| 3 | `SYS_getpid` | `long getpid(void)` | Returns the current spawn nesting depth (`1` for a program launched by the kernel shell, `2` for a program spawned by `ush`, etc.). This is a depth identifier, not a unique process ID. |
| 4 | `SYS_spawn` | `long spawn(const char *name, char *const argv[])` | Synchronously loads and runs a ramdisk program or boot-module fallback with the given argument vector. Returns the child's exit code, or `-1` on lookup/argument/loader error. |
| 5 | `SYS_open` | `long open(const char *path, long flags)` | Opens a ramdisk path. `flags` must be `0`. Paths are matched exactly against the ramdisk table (leading `/` required; no relative paths or cwd yet). Returns a dynamic fd (`>= 3`), or `-1` if the path is missing, `flags != 0`, or the fd table is full. |
| 6 | `SYS_readdir` | `long readdir(int fd, void *buf, size_t len)` | Reads the next direct child name from an open ramdisk directory into `buf` as a NUL-terminated string. Returns the name length excluding NUL, `0` at end of directory, or `-1` for an invalid/non-directory fd, invalid buffer, or insufficient buffer space (the iterator does not advance on failure). |
| 7 | `SYS_close` | `long close(int fd)` | Closes a dynamic ramdisk file or directory fd (`3 <= fd < 16`). Returns `0`, or `-1` for an invalid or already-closed fd. |
| 8 | `SYS_clear` | `long clear(void)` | Clears the VGA console and returns `0`. Serial output is not cleared. |

### Spawn details

- Program lookup checks the ramdisk first in `kernel/module.c`:
  - try the exact name,
  - for relative names, try `/bin/<name>` and then `/<name>`,
  - if no ramdisk entry is found, fall back to an exact match against a
    Multiboot2 module command line in `grub.cfg` (e.g. `echo`, `ush`).
- `argv` is a NULL-terminated array of user pointers to NUL-terminated
  strings. At most 16 arguments are accepted; each string may be up to 127
  bytes including the terminator. Passing `argv == NULL` supplies only
  `argv[0] = name`.
- The child runs to completion before `spawn` returns. Nested spawning is
  supported up to depth 4 (`UM_MAX_DEPTH`); deeper requests return `-1`.
- Each child gets a fresh PML4 (kernel upper half shared), its own ELF
  mappings, its own user stack, and a per-depth 16 KiB kernel stack used for
  `TSS.RSP0`.
- `ramdisk_lookup_program()` rejects directory entries, so a directory path
  falls back to boot-module lookup and fails cleanly as not found.

## Ramdisk and file descriptors

The ramdisk is a ustar archive loaded as the `initrd` Multiboot module. The
kernel parser stores each entry in a flat table:

```c
struct ramdisk_file {
    char path[PATH_BUF];   /* normalized leading "/" */
    const uint8_t *data;   /* direct-map pointer into initrd, NULL for dirs */
    uint64_t size;
    bool is_dir;
};
```

- `PATH_BUF` is 257 bytes (ustar prefix + `/` + name + NUL).
- `RAMDISK_MAX_FILE` is 64 entries, including synthesized directories.
- `/` is always present. Regular files from ustar typeflag `'0'` and explicit
  directories from typeflag `'5'` are stored; parent directories implied by a
  file path are synthesized into the same table if missing.
- File data points directly into the direct-mapped `initrd` module memory, so
  the parser does not copy file contents.
- `readdir` computes direct children by comparing the open directory path
  against the flat table: a child path must be `dir + "/" + name` (or
  `"/" + name` for root) with no additional `/` in `name`. Because
  synthesized directories are also table entries, names are not duplicated.

File descriptors are kept in a static per-spawn-depth table
`fd_table[UM_MAX_DEPTH + 1][FD_MAX]` in `kernel/syscall.c`:

- `FD_MAX = 16`; `0` is keyboard input, `1` is console output, and dynamic
  fds start at `3` and run through `15`.
- Each dynamic entry records one of `FD_FREE`, `FD_RAMDISK_FILE`, or
  `FD_RAMDISK_DIR`, plus the ramdisk entry pointer, file read offset, or
  directory scan index.
- An open file offset is independent per fd; two opens of the same file have
  independent offsets.
- The child's per-depth fd table is freed via `fd_table_free(depth + 1)` when
  the child returns from `usermode_enter()` (normally or via a fault), so
  unclosed descriptors do not leak across sequential spawns.

## User memory validation

`sys_write`, `sys_spawn`, `sys_open`, `sys_read`, and `sys_readdir` check
user ranges below `USER_TOP` and present page mappings (`user_mem_ok()`).
`sys_spawn` and `sys_open` copy path strings out of user memory with
`copy_user_string()`.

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

- No `fork`, `execve`, or `wait`; `spawn` is synchronous and nested.
- No timer preemption; ring-3 code runs with interrupts disabled except while
  blocked in `read`.
- No unique PIDs; `getpid` reports nesting depth.
- User copies are presence-checked but not fault-protected.
- Maximum `spawn` nesting is 4 and nested kernel stacks are a static `.bss`
  pool (`um_kstacks`).
- File descriptors are per-depth static slots, not inherited across `spawn`.
  Only ramdisk files and directories are supported; there is no `stat`, `seek`,
  or write-to-file.
- `open` accepts only flags `0`, requires exact normalized ramdisk paths, and
  has no current-working-directory or relative-path resolution.
- Ramdisk storage is a fixed 64-entry table; ustar types other than regular
  files and directories are rejected.
- All syscall errors return `-1`; there are no distinct `errno` values yet.
