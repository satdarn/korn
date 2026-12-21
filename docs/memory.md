# Memory model

Rough map of what exists today. See [boot.md](boot.md) for how the first
page tables are built.

## Virtual layout

Defined in `src/intf/x86_64/memlayout.h`. 48-bit canonical layout, split at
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
| `.rodata` | `0xFFFFFFFF8010F000` (phys `0x10F000`) |
| `.data` | `0xFFFFFFFF80110000` |
| `bss_start` | `0xFFFFFFFF80111000` |
| kernel stack (16 KiB) | `0xFFFFFFFF8011A160` – `0xFFFFFFFF8011E160` |
| `bss_end` | `0xFFFFFFFF8013E200` |
| `kernel_end` / `kernel_physical_end` | `0xFFFFFFFF8013F000` / `0x13F000` |
| VGA text buffer (direct map) | `0xFFFF8000000B8000` |
| boot PML4 | phys `0x101000` |
| boot stack | phys `0x106000` – `0x10A000` |
| `MODULE_EXEC_BASE` | `0xFFFF808000100000` |

Translation examples:

- `0xFFFFFFFF8010C3D0` → slot 511, PDPT 510, PD 0, 2 MiB page → phys `0x10C3D0`.
- `0xFFFF8000000B8000` → slot 256, PDPT 0, PD 0 → phys `0xB8000`.

## Physical memory (PMM)

`src/impl/kernel/pmm.c`.

- Bitmap over `MAX_FRAMES = 1<<20` frames = **4 GiB max**. The bitmap is
  128 KiB of static `.bss`.
- `pmm_init` marks everything used, frees `AVAILABLE` mmap ranges, then
  reserves:
  - `0x0 – 0x100000` (low memory)
  - `[kernel_physical_start, kernel_physical_end)` = `0x100000 – 0x13F000`
  - the Multiboot2 info blob
  - every Multiboot module (so ELF/flat images stay valid)
- `pmm_alloc_frame()` returns a **physical** address; `0` means failure.
  Frame 0 is never free, so 0 is a safe sentinel.
- `pmm_max_phys()` is the end of the highest usable region; the direct map is
  sized from it.
- No zeroing on alloc, no refcounts, no page-table bookkeeping.

## Paging API

`src/impl/x86_64/paging.c`, `src/intf/x86_64/paging.h`.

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

## Address spaces today

`paging_new_address_space()` exists but is **never called**. Everything runs
in the boot PML4 (phys `0x101000`).

### How a "program" runs now

`src/impl/kernel/module.c`, `src/user/testmod.asm`:

1. `find_module(name)` scans Multiboot2 `MODULE` tags, exact match on the
   NUL-terminated cmdline.
2. The flat blob is copied into freshly allocated frames, zero-padded.
3. It is mapped at `MODULE_EXEC_BASE + offset` in the **kernel** PML4 with
   `PTE_PRESENT|PTE_WRITABLE` — upper half, no `PTE_USER`, no `PTE_NX`.
4. The base address is cast to `void (*)(void)` and called **in ring 0**.
5. Pages are unmapped and freed on return.

`runmod` is triggered from `shell_input`, which runs inside the keyboard IRQ
handler (`keyboard.c:255` → `sh.c:100`). Interrupt gates clear `IF`, so the
module executes with interrupts disabled, in IRQ context. Fine for a tiny
blob; not usable for a real process that blocks or needs preemption.

`testmod.asm` uses port I/O (`in`/`out`) for COM1 and writes VGA through the
direct map. Ring 3 cannot do port I/O (IOPL=0, no I/O bitmap), so user
programs will need syscalls for output.

## Proposed userspace map

```
USER
0x0000000000400000   ET_EXEC link base for user programs
0x00007FFFFFFFC000   user stack, 4 pages (16 KiB), grows down
0x00007FFFFFFFB000   guard page (unmapped)
0x0000800000000000   USER_TOP

KERNEL (shared)
0xFFFF800000000000   direct map
0xFFFF808000000000   KERNEL_HEAP_BASE
  +0x00000000        kmalloc heap (later)
  +0x01000000        MODULE_EXEC_BASE (existing staging area)
  +0x02000000        per-process kernel stacks, stride 0x20000
                     [S, S+0x1000) guard, [S+0x1000, S+0x20000) stack
                     rsp0 = S + 0x20000
0xFFFFFFFF80000000   kernel image
```

Slot 257's PDPT is shared, so all kernel stacks are mapped in every address
space. That is required when switching `CR3` while running on one of them,
and user code cannot touch them (no `PTE_USER`). Give each process a distinct
range; other processes seeing the mapping is harmless.

Simplest first version: allocate kernel stacks as frames and use
`PHYS_TO_VIRT(frame)`. Always mapped, no guard pages.
