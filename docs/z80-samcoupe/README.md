# SAM Coupé (arch/z80-samcoupe/samcoupe)

tizix on a SAM Coupé: Z80 6MHz, 512KB RAM in 32 pages of 16KB, ASIC paging, the mode 3 screen (64x24 text), a WD1772 3.5" floppy.
It runs on MAME (`samcoupe`) to the shell, with our own stand-in ROM, and `python3 python/test_z80_samcoupe.py` passes 8/8.
Typing in a MAME window was checked by hand.  It has never run with the real SAM ROM or on a real machine.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Disk | `make ARCH=z80-samcoupe` → `disks/sam.mgt` | An MGT image of 800KB (80 cylinders, 2 sides, 10 x 512B, ids 1-10). Sector 0 is unused; a FAT12 volume starts at sector 1, and its reserved sectors hold the kernel and `hi.s` (`mkdisk.py`, the layout of arch/z80-amstradcpc). `disks/fat.img` is the volume, made once by `mkfatdisk.sh` and kept between builds. |
| Boot | `tools/samrom.s` | Our ROM. At reset ROM 0 is at 0x0000. The ROM maps RAM pages 2-3 at 0x8000, copies its loader to 0xE000, maps RAM pages 0-1 at 0x0000 (ROM off), reads `hi.s` (8 sectors) to 0xF000 and the kernel (64 sectors) to 0x0100 from drive 1, and jumps to 0x0100. A read is retried after an error. |
| Kernel start | `crt0.s` | LMPR (port FA) = 0x20 and HMPR (FB) = 2 give RAM pages 0-3; no line interrupt (F9 = 0xFF); IM 1. The rest is shared with the other Z80 ports (`arch/common-z80`). |
| Screen code | `hi.s` (at 0xF000) | Draws characters, clears rows, scrolls, the cursor, the font, the key tables and a text shadow of the screen. |
| Console | `console.c` | The cursor and the ESC [ H / J / K, CR, LF, BS parsing; it calls into `hi.s`. The keyboard scan through ports FE and F9, a 128-character key queue. |
| Disk driver | `diskio.c` | Drive 1's WD1772, polled, interrupts off for each 512B sector. Ports 0xE0-0xE3 for side 0, 0xE4-0xE7 for side 1 (address bit 2 is the side). FAT12 read and write. |
| Timer | `crt0.s` | The ASIC's 50Hz frame interrupt, a pulse of about 20 us that needs no acknowledge. `TICK_HZ=50`. The clock, the key scan and the scheduler run at every interrupt. |
| Stand-in ROM | `tools/mkroms.py`, `tools/samrom.s` | `rom31.z5` (MAME's default BIOS entry, "v3.1"), into `~/mame/roms/samcoupe`. No SAM ROM code. |

Memory map:

| Address | Use |
| --- | --- |
| 0x0100-0x7FFF | Kernel (254 x 128B loaded) |
| 0x8000-0xEFFF | Process blocks (RAM pages 0-3) |
| 0xF000 | `hi.s` entry points (draw, clrrow, scroll, cursor, init) |
| 0xF290-0xF30F | The console's key queue (128 bytes) |
| 0xF3F0-0xF3F4 | `hi.s` arguments (character, row, column), a saved SP |
| 0xF400 | Text shadow (64 x 24, read by the tests) |
| 0xFC00 | Font (96 x 8 bytes) |
| 0xFF00 | Keyboard tables (`keys.inc`: plain, Shift, Symbol) |

The screen is RAM pages 4-5 (mode 3, 512 x 192, 2 bits a pixel).  It is mapped at 0x0000 only inside `hi.s`.
Pages 6-31 are not used yet.

## Implementation notes

- **The screen is mapped only inside `hi.s`.**  `hi.s` lives in block 7 (0xF000 and up), which the kernel and the
  process slots do not touch.  It maps pages 4-5 at 0x0000 (LMPR 0x24) with interrupts off, on a private stack, draws,
  then maps RAM back.
- **Scrolling copies.**  The SAM has no hardware scroll, so a scroll copies 23KB of the screen.
- **No boot sector.**  Our ROM reads fixed sectors (kernel from sector 2, `hi.s` after it).  The kernel and `hi.s` sit
  in the FAT12 volume's reserved sectors, so the volume stays a plain FAT12 disk.
- **Keys are polled besides the interrupt.**  The frame interrupt is a short pulse, as on the ZX.  It is lost when it
  falls inside a DI section: drawing, a disk sector, the wait loop of `kgetchar`.  So the keys are also polled in the
  idle loops and after each character drawn (`kb_poll`).  The poll does one cheap read of all rows and a full scan only
  when something changed.  The scan always runs with DI, so that the ISR does not scan at the same time.
- **The cursor is not drawn while a character is drawn.**  A flag is set while `con_putc` runs.  Without it, a process
  preempted inside `con_putc` would later leave a stray cursor at the old column.
- **The keys come from MAME's definitions.**  `keys.inc` was made from MAME 0.264's `samcoupe.cpp`.  Shift and Symbol
  give the characters printed on the keys; CTRL + a letter is a control character (CTRL + C = Break); CAPS toggles
  capitals; DELETE = backspace; the cursor keys send ESC [ A-D.  MAME gives the SAM no `|` key, so Symbol + INV = `|`
  (our choice).
- **Checked against MAME's sources.**  LMPR / HMPR / VMPR, mode 3's layout, the CLUT port, the keyboard ports, the
  WD1772 ports with the side on address bit 2 and the MGT layout follow MAME 0.264's `samcoupe.cpp` and
  `drive/floppy.cpp`.

## Running it

- `make ARCH=z80-samcoupe run` opens MAME in a window (`tools/run.sh`), at the lowest priority (`nice -n 19`), with
  `-natural -sound none -video soft`.  `MAME_OPTS=""` gives MAME's defaults.  It needs `DISPLAY`.
- `run.sh` makes the stand-in ROM when it is missing, and runs a copy of the disk, so the built image is never changed.
- MAME warns that the ROM checksum is wrong; that is expected.
- Keys: the host keys stand for the SAM keys at the same place.  Ctrl = Symbol (Symbol + / (INV) = `|`), Left Alt = CTRL.
  `-natural` is used so that a press shorter than a frame (as through VNC) is not lost.
- By hand on MAME, typing was accepted but felt a little sluggish.
- The batch test (`python3 python/test_z80_samcoupe.py`) runs MAME with no window and `-nothrottle`.  Its Lua script
  (`python/test_z80_samcoupe.lua`) presses the key matrix lines directly, from a map made from `keys.inc`, because
  MAME's natural keyboard has no `|` for the SAM.  It reads the screen from the text shadow.  `SAM_SNAP=DIR` also saves
  a PNG of the last screen.

## Open issues

Provisional (check first on a real machine):
- The keys, in particular the Shift and Symbol characters, Symbol + INV = `|` and the cursor keys.
- Booting with the real SAM ROM, and the WD1772 timing on a real drive.
- How much the clock runs slow, and the speed.

Known:
- The clock runs slow: the frame interrupt is lost while interrupts are off (a scroll, a disk sector).  `uptime` showed
  5 seconds where the other ports show about 12 for the same test.
- It is not known whether it is fast enough for real use: the batch test runs MAME without throttling.

Not done: key repeat, the use of pages 6-31.
