# Sharp X68000 (arch/m68k-x68000)

tizix on a Sharp X68000: MC68000, 1MB RAM at least, a 2HD floppy (1024-byte sectors, FAT12).
It boots from a floppy image on XM6G (XM6 Type G, under Wine) with a real IPL-ROM, to the shell.
The console and the disk go through the ROM's IOCS, so no X68000 hardware is programmed directly.
`make -C arch/m68k-x68000 test` runs `tools/x68k_tests.txt` on XM6G.  It has never run on a real X68000.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Disk image | `make ARCH=m68k-x68000` → `build/arch/m68k-x68000/obj/disk.xdf` | `tools/make_xdf.py`: 77 x 2 x 8 sectors of 1024 bytes (1,261,568 bytes), FAT12 with the BPB of a Human68k 2HD disk.  The kernel is `TIZIX.SYS`. |
| Boot sector | `boot_ipl.s` | The ROM IPL loads sector 0 to $2000 and jumps there.  The code at offset $3E finds `TIZIX.SYS` in the root, loads it at $10000 with IOCS `_B_READ`, and jumps. |
| Kernel start | `crt0.s`, `kmain.c` | Clears bss, installs vectors 2-11 (exception report), TRAP #0 (kexec), TRAP #1 (yield) and the Timer-C hook.  The ROM's other vectors stay.  `kmain` calls the shared `init()`. |
| Console | `console.c` | Output with IOCS `_B_PUTC` (it handles ESC sequences).  Input with `_B_KEYSNS` / `_B_KEYINP`, never waiting.  Every byte printed also goes to a ring at $0FF000. |
| Disk | `diskio.c` | FatFs with 1024-byte sectors.  A logical sector becomes N C H R for IOCS `_B_READ` / `_B_WRITE`; the device comes from the boot device (IOCS $8E). |
| Timer | `crt0.s` | The ROM's MFP Timer-C at 100Hz (vector $45).  `TICK_HZ=100`. |
| Loader | `loader.c`, `user/` | Position-independent commands (`-mpcrel`) loaded into 32KB slots, as on m68k-mega. |
| Test harness | `tools/xm6run.py`, `tools/x68k_tests.txt` | Starts XM6G on its own Xvfb display and reads the console ring from the XM6G process memory. |

Memory map (1MB minimum):

| Address | Use |
| --- | --- |
| $000000-$00FFFF | ROM vector table and IOCS work area (only the vectors above are changed) |
| $010000-$018FFF | Slot 0: the kernel, image and bss, 36KB |
| $019000-$0F8FFF | Slots 1-28: commands, 32KB each |
| $0F9000-$0FEFFF | Kernel stack (top $0FF000) |
| $0FF000-$0FFFFF | Console output ring (`TZXLOG01`, for the tests) |

## Implementation notes

- **IOCS only.**  `TRAP #15` with the call number in `d0`; `d0` is the only result.  Keeping to the ROM avoids
  programming the FDC, the keyboard and the screen, and should carry over to real machines.
- **A genuine-looking boot sector.**  Sector 0 starts `60 3C 90 "X68IPL30"`, then a standard FAT BPB (1024 B/sector, 1
  reserved, 2 FATs x 2 sectors, 192 root entries, media $FE).  The loader is our own; no Sharp code is used.
- **FatFs accepts the 68000 branch.**  `FF_JMPBOOT_BRA68K` lets FatFs take the $60 (`bra.s`) first byte, and $55AA is
  added at offset 510 because FatFs wants it.
- **Only bit 30 of a disk result is an error.**  The other bits are status; for example a top byte of $20 is the FDC
  ST3 "ready".
- **No task switch during disk I/O.**  IOCS waits for FDC / DMA interrupts.  `diskio.c` lowers the interrupt mask for
  the call and sets `plat_noswitch`, so IOCS is never entered twice.  The Timer-C tick still counts.
- **The tick is the ROM's.**  `crt0.s` hooks Timer-C, calls the ROM handler first, then does the kernel tick and the
  round-robin switch.
- **The tests do not look at the screen.**  The kernel copies its output into the ring at $0FF000.  XM6 keeps main RAM
  with every 2 bytes swapped, so `xm6run.py` finds the ring by its reversed magic.
- **vi on IOCS.**  A bare `ESC [H` is not supported by the IOCS console, which needed a fix in `vi`.

## Running it

- Needs m68k-elf-gcc 8.x (default `~/tools/m68k/bin`, or `M68K=`), mtools, dosfstools and Python 3.
- By hand: have `IPLROM.DAT` and `CGROM.DAT` where XM6G finds them, open `disk.xdf` in FDD0 and reset.  `TIZIX BOOT`,
  the kernel banner and `[/root]# ` appear.  `make -C arch/m68k-x68000 xm6` prints these steps.
- XM6G warns when the CGROM is not a genuine one; choose "continue" (the harness clicks it).
- The harness: `python3 -u arch/m68k-x68000/tools/xm6run.py tests arch/m68k-x68000/tools/x68k_tests.txt`.
  `xm6run.py` also has `boot`, `run "cmd" ...` and `shot out.png`.
- XM6G and the ROM images are not in this repo.  The harness looks in `~/tools/xm6/` (`XM6_DIR`), and uses display
  `:98` (`X68K_DISPLAY`).  It never touches the host keyboard, mouse or screen.
- Wine must be able to open `/proc/<pid>/mem`, which holds when the harness started XM6G itself.
- `make test` rebuilds the disk image first, so each run starts from a clean disk.
- A test line is `command<TAB>expected`: empty = no output, `!text` = must not contain, `~regex` = must match.
  `@vitest` runs a vi session.
- Keys: the arrow keys become `ESC [ A-D`; other keys without a character are dropped.
- Real hardware: write the `.xdf` to a 2HD disk and boot from FDD0, at your own risk.

## Open issues

Provisional (check on a real machine):
- Everything: it has only been run on XM6G.  FDD timing on real drives is not verified.
- Other emulators (XEiJ, MAME, the MiSTer core) have not been tried.

Known:
- It boots only from FDD0 with the IPL-ROM present.
- The clock starts at 1970-01-01 (no RTC).
- The top README counts 27 tests; `x68k_tests.txt` now has more lines.  The latest pass count is not recorded here.
- Some files are not part of the build: `bootloader.s` (a direct-FDC loader), `bootstub.s`, `m68ksim.c`,
  `tools/x68k_run.py`, `tools/xeij_harness.py` and `tools/bin2romh.py` are early harness sources.

Not done: a hard disk (SASI / SCSI), FDD1, memory above 1MB, the RTC.  Human68k programs do not run: tizix boots
from the boot sector and does not use Human68k at all.
