# x86 real mode in 64KB (arch/x86-ia16tiny)

A copy of `x86-ia16` squeezed to boot on a PC with only 64KB of RAM: 8088 or later, PC BIOS, a FAT12 floppy, the same
text screen, keyboard and COM1 console. It was split off when `x86-ia16` moved to a 128KB floor.
It runs on QEMU only, with a software memory cap. The last recorded regression run (before the split, 64KB with
5 slots) passed 85 checks, with `vi`, background jobs and pipes working. It has never run on a real machine.

## Structure

The parts are the same as in `x86-ia16` (see [../x86-ia16/README.md](../x86-ia16/README.md)); only the differences
are listed.

| Part | Where | What is different |
| --- | --- | --- |
| Build | `make ARCH=x86-ia16tiny` → `disk/floppy_tz.img` | `Makefile.tz` with `TZ_MAXSLOT=8` by default (24 in `x86-ia16`). |
| Kernel place | `Makefile.tz`, `link-kernel.ld` | The kernel at physical 0x600 (KSEG 0x0060), just above the BIOS data and boot info. Its stack is 0x280 bytes (640B) right after bss; the pool starts at the next 4KB block. |
| File system | `tz/fs.c` | One tzcc module: a small FAT12 (from `fat12min.c`) with the backend, `vfs` and `dev` folded in. 8.3 names, one volume, one 512B window. `/dev` has only `null`, `fda` (read only) and `fdb` (listed only). The shared FatFs is not used. |
| DRIVER | `tz/drv16.c`, `tz/drv16e.S` | The resident stdio for the commands, as in `x86-ia16`, without the COM2 part (`tz/drvtty.S`). |
| vi | `user/viasm/viasm.s` | Besides `vi.bin`, a `viasm.bin`: `vi` as one hand-kept assembly file, started from ia16-gcc's output. `vi` has undo only when its text area has room (`VI_UNDO_OPT`). |
| Network | `Makefile` | The network commands are always built into the 1.44MB image (they are left out only for `FDD=pcxt`). |

Memory map (from `Makefile.tz`):

| Physical | Use |
| --- | --- |
| 0x0000-0x04FF | Interrupt vectors, BIOS data area |
| 0x0510-0x0519 | Boot drive and memory sizes from stage2 |
| 0x0600- | Kernel: text, data, bss, then a 640B stack |
| Next 4KB boundary - end of RAM | Pool of 4KB blocks (stage2 copies itself to the last 4KB first, and that place becomes pool) |

## Implementation notes

- **The whole kernel is tzcc code.**  The file system too, so there is no ia16-gcc stack and no FatFs trampoline:
  everything runs on the caller's stack (`SC_PSTACK=1`).
- **Low placement, as MINIX does.**  The kernel sits right above the BIOS area, and its stack right after bss, so
  the kernel takes only what it needs of the 64KB.
- **tzcc limits shape `tz/fs.c`.**  tzcc has no 32-bit type, so file position and size are kept as two words. Sector
  and cluster numbers fit 16 bits on a floppy. Values that can reach 0x8000 are compared with `ult()`.
- **Fewer slots by default.**  `TZ_MAXSLOT` sizes the slot tables inside the kernel; the default of 8 leaves room
  for the tzcc code. The recorded 64KB run used 5.

## Running it

- The same toolchain and commands as `x86-ia16`: `make ARCH=x86-ia16tiny clean all run` runs it on QEMU.
- A smaller machine is simulated with the software cap `MEMCAP_KB=N` (QEMU itself cannot go below 1MB).
- `tz/check.sh` builds and boots it; `tools/test_interactive.py` is the regression suite. It takes
  `disk/floppy.img` unless `TIZIX_IMG=disk/floppy_tz.img` is set.
- `arch/x86-ia16tiny/*.md` (BOOTMAP, KERNEL-DIET, REALHW, X86IA16) are copies of the `x86-ia16` notes as they were
  at the split; they describe `x86-ia16`, not this layout.

## Open issues

Known:
- It has not been tested on its own since the split from `x86-ia16`; the 85-check result was taken before it.
- The 64KB budget is tight: the shell takes 2 blocks and the DRIVER 1, so few commands fit beside them.
- `VI_UNDO_OPT` and `viasm` were recorded as not tested at the split.

Not done: later work in `x86-ia16` is not carried over. This copy has no `.arch i8086,jumps` in `crt0.s` (so it may
not run on a real 8088), no PC/XT keyboard ring, and no COM2 in the DRIVER.
