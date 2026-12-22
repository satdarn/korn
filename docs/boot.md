# Boot sequence

Target: x86_64, Multiboot2 via GRUB, higher-half kernel.

Relevant files:

- `targets/x86_64/linker.ld`
- `targets/x86_64/iso/boot/grub/grub.cfg`
- `arch/x86_64/boot/header.asm`
- `arch/x86_64/boot/main.asm`
- `arch/x86_64/boot/main64.asm`
- `kernel/main.c`

## Stages

Addresses below are from the current link. Entry point comes from the ELF
header (`e_entry`), not from a fixed convention.

| Stage | Mode | Address | Notes |
|---|---|---|---|
| GRUB | 32-bit | entry `0x100040` | loads `PT_LOAD` segments by physical address; `EAX=0x36d76289`, `EBX`=Multiboot2 info physical address |
| `start` | 32-bit | `0x100040` | `esp = boot_stack_top` (~`0x10A000`), `edi = ebx` |
| checks | 32-bit | | multiboot magic, CPUID, long-mode support |
| `setup_page_tables` | 32-bit | | builds five tables at physical `0x101000..0x106000` |
| `enable_paging` | 32-bit | | `CR3 = 0x101000`, `CR4.PAE`, `EFER.LME|NXE`, `CR0.PG|WP` |
| `long_mode_start` | 64-bit | `0x100020` (low) | zero `ss/ds/es/fs/gs`, `jmp higher_half` |
| `higher_half` | 64-bit | `0xFFFFFFFF8010A2C0` | clear `.bss`, `rsp = kernel_stack_top`, `call kernel_main` |
| `kernel_main` | 64-bit | `0xFFFFFFFF8010CA27` | init sequence below |

The boot GDT is a throwaway used only for the far jump into long mode. The
real GDT is built by `gdt_init()` and reuses the same selector numbers
(`0x08` code, `0x10` data).

## Boot page tables

`main.asm` builds one PML4 with three entries. All three end up pointing at
the same 512-entry page directory of 2 MiB huge pages:

```
PML4[0]   -> pdpt_identity -> pd   virt 0x0000000000000000 + p   (temporary)
PML4[256] -> pdpt_direct   -> pd   virt 0xFFFF800000000000 + p   (direct map)
PML4[511] -> pdpt_kernel   -> pd   virt 0xFFFFFFFF80000000 + p   (kernel image)
```

- `pdpt_kernel` is indexed at **510**: `0xFFFFFFFF80000000 >> 30 & 0x1FF == 510`.
- PD entries are `0x83` = present | writable | 2 MiB page. No NX.
- Only the first 1 GiB of physical RAM is mapped at boot.
- `paging_init()` later extends the direct map to `pmm_max_phys()` and drops
  `PML4[0]` (the identity map), then reloads CR3 to flush the TLB.

## `kernel_main` init order

From `kernel/main.c`:

```
console_init()       serial_init(), vga_init()
gdt_init()           real GDT + TSS, ltr
idt_init()           PIC remap, 48 stubs, lidt
mb2_init()           store info phys, switch pointer to direct map
pmm_init()           bitmap from Multiboot mmap, reserve kernel/mb2/modules
paging_init()        extend direct map, create PML4[257], drop PML4[0]
module_run_elf("hello")  boot-time ring-3 smoke test
keyboard_init()      register IRQ1 handler in IDT
interrupts_enable()  sti
shell_run()          never returns; waits on keyboard events
```

Ordering constraints:

- `pmm_init` must run before `paging_init` (paging allocates frames).
- `mb2_init` runs before `pmm_init` and switches to `PHYS_TO_VIRT` because the
  identity map is dropped later.
- After `paging_init`, all device access must use the direct map. `vga.c`
  already caches `PHYS_TO_VIRT(0xB8000)`.

## Memory at handoff

`higher_half` zeroes `[bss_start, bss_end)` before setting `rsp`, so the
kernel stack (which lives in `.bss`) is safe to use afterwards. `rdi` holds
the Multiboot2 info physical address and is passed to `kernel_main`.

See [memory.md](memory.md) for the full address map.
