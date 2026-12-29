# Memory model

Rough map of what exists today. See [boot.md](boot.md) for how the first
page tables are built.

## Virtual layout

Defined in `include/arch/x86_64/memlayout.h`. 48-bit canonical layout, split at
`USER_TOP`.

| Range | PML4 slot | Meaning |
|---|---|---|
| `0x0000000000000000` – `0x00007FFFFFFFFFFF` | 0–255 | user space (128 TiB), per-process |
| `0xFFFF800000000000` – ... | 256 | direct map of all physical RAM, 2 MiB pages |
| `0xFFFF808000000000` – ... | 257 | kernel heap / kernel mappings (PDPT exists, nothing mapped) |
| `0xFFFFFFFF80000000` – ... | 511 | kernel image, `virt = KERNEL_VMA + phys` |

```c
#define USER_TOP          0x0000800000000000ULL
#define DIRECT_MAP_BASE   0xFFFF800000000000ULL
#define KERNEL_HEAP_BASE  0xFFFF808000000000ULL
#define KERNEL_VMA        0xFFFFFFFF80000000ULL

PHYS_TO_VIRT(p)         ((void *)((uint64_t)(p) + DIRECT_MAP_BASE))
DIRECT_TO_PHYS(v)       ((uint64_t)(v) - DIRECT_MAP_BASE)
KERNEL_IMAGE_TO_PHYS(v) ((uint64_t)(v) - KERNEL_VMA)
```

## Kernel image symbols (current link)

| Symbol | Value |
|---|---|
| `KERNEL_VMA` | `0xFFFFFFFF80000000` |
| `kernel_physical_start` | `0x100000` |
| `.text` | `0xFFFFFFFF8010A000` (phys `0x10A000`) |
| `.rodata` | `0xFFFFFFFF80112000` (phys `0x112000`) |
| `.data` | `0xFFFFFFFF80113000` |
| `bss_start` | `0xFFFFFFFF80114000` |
| kernel stack (16 KiB) | `0xFFFFFFFF80114090` – `0xFFFFFFFF80118090` |
| `um_kstacks` (4 × 16 KiB) | `0xFFFFFFFF80122720` – `0xFFFFFFFF80132720` |
| ramdisk `files[64]` table | `0xFFFFFFFF801327A0` |
| `bss_end` | `0xFFFFFFFF80156FE0` |
| `kernel_end` / `kernel_physical_end` | `0xFFFFFFFF80157000` / `0x157000` |
| VGA text buffer (direct map) | `0xFFFF8000000B8000` |
| boot PML4 | phys `0x101000` |
| boot stack | phys `0x106000` – `0x10A000` |
| `MODULE_EXEC_BASE` | `0xFFFF808000100000` |

Translation examples:

- `0xFFFFFFFF8010A2C0` → slot 511, PDPT 510, PD 0, 2 MiB page → phys `0x10A2C0`.
- `0xFFFF8000000B8000` → slot 256, PDPT 0, PD 0 → phys `0xB8000`.

## Physical memory (PMM)

`kernel/pmm.c`.

- Bitmap over `MAX_FRAMES = 1<<20` frames = **4 GiB max**. The bitmap is
  128 KiB of static `.bss`.
- `pmm_init` marks everything used, frees `AVAILABLE` mmap ranges, then
  reserves:
  - `0x0 – 0x100000` (low memory)
  - `[kernel_physical_start, kernel_physical_end)` = `0x100000 – 0x157000`
  - the Multiboot2 info blob
  - every Multiboot module (so ELF/flat images and the `initrd` archive stay
    valid)
- `pmm_alloc_frame()` returns a **physical** address; `0` means failure.
  Frame 0 is never free, so 0 is a safe sentinel.
- `pmm_max_phys()` is the end of the highest usable region; the direct map is
  sized from it.
- No zeroing on alloc, no refcounts, no page-table bookkeeping.

## Ramdisk storage

`kernel/ramdisk.c` parses the `initrd` Multiboot module into a static table in
kernel `.bss`:

```c
struct ramdisk_file files[RAMDISK_MAX_FILE]; /* 64 entries */
```

Each entry holds a normalized `path[257]`, a `data` pointer, a `size`, and an
`is_dir` flag. Regular-file data points directly into the direct-mapped
`initrd` module memory; no contents are copied, so PMM must keep module memory
reserved for the lifetime of the kernel. The parser accepts ustar regular
files (`'0'`) and directories (`'5'`), synthesizes missing parent directory
entries from file paths, and always registers `/`. Directory entries and
synthesized directories are stored in the same flat table used by
`ramdisk_find()` and `readdir`.

The rootfs archive is staged from `rootfs/` plus the userspace ELFs under
`/bin` during the build. The table is fixed-size and requires no kernel heap;
see [syscalls.md](syscalls.md) for the ramdisk syscall and fd interface.

## Paging API

`arch/x86_64/mm/paging.c`, `include/arch/x86_64/paging.h`.

- `map_page(pml4_phys, virt, phys, flags)`
  - 4 KiB leaves only, physical and virtual must be page aligned.
  - Enforces `virt < USER_TOP` ⇔ `PTE_USER` (lower half is user, upper half is
    kernel).
  - Allocates missing intermediate tables and sets `PTE_USER` on each parent
    as it descends.
  - Refuses to overwrite a present leaf.
  - Cannot split an existing 2 MiB huge page.
  - `invlpg` on the mapped address; no cross-CPU shootdown.
- `unmap_page` returns the frame but does not free tables.
- `virt_to_phys` understands huge pages.
- `paging_new_address_space()` allocates a zeroed PML4 and copies entries
  **256–511** from the kernel PML4. The lower half starts empty.

Consequences:

1. The upper half is **shared by pointer**, not deep-copied. Adding a mapping
   inside a shared PDPT/PD (e.g. under `KERNEL_HEAP_BASE`) is visible in every
   address space. Replacing a top-level `PML4[i]` entry later is not.
2. Create every kernel PML4 slot **before** creating any process. Slots 256,
   257, 511 exist today. A new slot added later would be missing from existing
   address spaces.
3. Tear-down must free only PML4 0–255 (user leaves + lower-half tables) and
   never the shared upper-half tables.

## Address spaces and user processes

Every ring-3 program gets a fresh PML4 from `paging_new_address_space()`
(lower half empty, upper kernel slots shared). `paging_destroy_address_space()`
frees the lower-half frames and page tables after the program exits.

### How a ring-3 program runs

`kernel/module.c`, `kernel/ramdisk.c`, `kernel/elf.c`, `kernel/syscall.c`:

1. `ramdisk_lookup_program(name)` checks the ramdisk first (exact path, then
   `/bin/<name>` and `/<name>` for relative names). If no ramdisk entry is
   found, `find_module(name)` scans Multiboot2 `MODULE` tags for an exact
   match on the NUL-terminated cmdline. The returned ramdisk entry or module
   provides the ELF image bytes.
2. `elf_load()` validates the ELF64 `ET_EXEC`, maps each `PT_LOAD` page with
   `PTE_USER` and W^X (`PTE_WRITABLE` only for `PF_W`, `PTE_NX` unless `PF_X`),
   copies file bytes through the direct map, and zeroes BSS.
3. Four user-stack pages ending at `USER_TOP` are mapped. The initial stack is
   built in place with `argc`, `argv[]`, and a NULL `envp` terminator; the
   stack pointer is 16-byte aligned.
4. The kernel saves the parent PML4, switches to the child PML4, sets
   `TSS.RSP0` to a per-depth kernel stack (`um_kstacks[4][16 KiB]` in `.bss`),
   and `usermode_enter()` `iretq`s to ring 3.
5. Syscalls use `int 0x80` (DPL3 gate). `exit()` and faults long-jump through
   `usermode_exit()` back to the caller of `usermode_enter()`, restoring the
   parent PML4 / `TSS.RSP0` for nested synchronous `spawn()`.
6. `paging_destroy_address_space()` frees the child's frames.

The kernel shell runs in the normal kernel loop (`shell_run`), not in the
keyboard IRQ. The keyboard IRQ only enqueues events into a ring buffer;
`read(0)` drains it with `sti; hlt; cli` waiting when empty.

`runmod` still runs a flat blob in ring 0 for recovery testing (`testmod.asm`,
port I/O to COM1/VGA). Ring-3 programs use syscalls for output instead.

## Userspace map

```
USER
0x0000000000400000   ET_EXEC link base for user programs
0x00007FFFFFFFC000   user stack, 4 pages (16 KiB), grows down
0x00007FFFFFFFB000   guard page (unmapped)
0x0000800000000000   USER_TOP

KERNEL (shared)
0xFFFF800000000000   direct map
0xFFFF808000000000   KERNEL_HEAP_BASE
  +0x01000000        MODULE_EXEC_BASE (ring-0 flat module staging)
0xFFFFFFFF80000000   kernel image (includes um_kstacks and ramdisk table in .bss)
```

`um_kstacks` and the ramdisk `files[]` table live in kernel `.bss` and are
mapped in every address space via the shared upper-half PML4 entries. Each
nesting depth gets its own 16 KiB kernel stack; a future process table will
replace this static pool with per-process allocations and guard pages.
