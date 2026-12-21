# Korn docs

Rough notes on the current state of the kernel and the path to a userspace
shell. Everything here was derived from the source and from the linked
`dist/x86_64/kernel.bin` (see `readelf -lW`, `nm`), not from a spec.

- [boot.md](boot.md) — boot sequence from GRUB to `kernel_main`, page-table
  setup, init order.
- [memory.md](memory.md) — virtual/physical layout, PMM and paging API,
  address spaces, how a "program" runs today.
- [roadmap.md](roadmap.md) — gaps, target design (ring 3, syscalls, ELF),
  milestones M0–M6, known bugs and risks.

Addresses drift as the kernel grows. To refresh the symbol table:

```sh
make build-x86_64
readelf -lW dist/x86_64/kernel.bin
nm dist/x86_64/kernel.bin | sort
```

Status: pre-userspace. The kernel runs a ring-0 shell and can execute flat
binaries in ring 0. There is no ELF loader, no ring 3, and no syscalls yet.
