# Enterprise 128 (arch/z80-enterprise/ep128)

tizix on an Enterprise 128: Z80 4MHz, 128KB RAM, Dave paging and timers, Nick video (80x25 text), an EXDOS card (WD1770, 3.5" 720KB drive).
It runs on MAME (`ep128 -exp exdos`) to the shell, with our own stand-in ROMs, and `python3 python/test_z80_enterprise.py` passes 8/8.
It has never run with the real EXOS / EXDOS ROMs or on a real machine.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Disk | `make ARCH=z80-enterprise` → `disks/ep128.img` | A raw 720KB disk (80 cylinders, 2 sides, 9 x 512B, ids 1-9; MAME's "ep64" format). Sector 0 is unused; a FAT12 volume starts at sector 1, and its reserved sectors hold the kernel and `hi.s` (`mkdisk.py`, the layout of arch/z80-amstradcpc). `disks/fat.img` is the volume, made once by `mkfatdisk.sh` and kept between builds. |
| Boot | `tools/exos.s` | Our system ROM. At reset Dave maps ROM segment 0 at all four pages. The ROM maps RAM segment FB at page 3, copies its loader to 0xE000, maps RAM F8-FA, reads `hi.s` (8 sectors) to 0xF000 and the kernel (64 sectors) to 0x0100 with the WD1770, and jumps to 0x0100. A read is retried after an error. |
| Kernel start | `crt0.s` | RAM segments F8-FB at pages 0-3 (Dave B0-B3), the stack, IM 1, Dave's 50Hz interrupt; the rest is shared with the other Z80 ports (`arch/common-z80`). |
| Screen code | `hi.s` (at 0xF000) | Draws characters, clears rows, scrolls, the cursor, the line parameter table (LPT), the font, the key tables and a text shadow of the screen. |
| Console | `console.c` | The cursor and the ESC [ H / J / K, CR, LF, BS parsing; it calls into `hi.s`. The keyboard scan through Dave port B5, a 128-character key queue. |
| Disk driver | `diskio.c` | The EXDOS WD1770, polled, interrupts off for each 512B sector, drive 0 only. FAT12 read and write. |
| Timer | `crt0.s` | Dave's "1kHz/50Hz" source set to 50Hz (A7), enabled and its latch cleared through B4. `TICK_HZ=50`. The clock, the key scan and the scheduler run at every interrupt. |
| Stand-in ROMs | `tools/mkroms.py`, `tools/exos.s` | `9256ds-0019_enter08-45-a.u2` (our system ROM) and `exdos13.rom` (32KB of 0xFF: our loader drives the WD1770 itself), into `~/mame/roms/ep128`. No Enterprise or EXDOS code. |

Memory map:

| Address | Use |
| --- | --- |
| 0x0100-0x7FFF | Kernel (254 x 128B loaded) |
| 0x8000-0xEFFF | Process blocks (RAM segments F8-FB) |
| 0xF000 | `hi.s` entry points (draw, clrrow, scroll, cursor, init) |
| 0xF290-0xF30F | The console's key queue (128 bytes) |
| 0xF3F0-0xF3F4 | `hi.s` arguments (character, row, column), the top row, a saved SP |
| 0xF400 | Text shadow (80 x 25, read by the tests) |
| 0xFC00 | Font (96 x 8 bytes) |
| 0xFF00 | Keyboard tables (`keys.inc`) |

Video RAM segment FC holds the screen (2-colour PIXEL mode, 640 x 200); segment FD holds the LPT.
Segments FE and FF are not used yet.

## Implementation notes

- **Video RAM is mapped only inside `hi.s`.**  The kernel never maps the screen.  `hi.s` lives in block 7 (0xF000 and
  up), which the kernel and the process slots do not touch.  It maps FC and FD at 0x4000 and 0x8000 with interrupts off,
  on a private stack, draws, then maps RAM back.
- **Scrolling rewrites the LPT, not the bitmap.**  The LPT has one 8-line block per text row.  A scroll changes the
  start addresses of the 25 text blocks and clears the new bottom row.
- **No boot sector.**  Our ROM reads fixed sectors (kernel from sector 2, `hi.s` after it).  The kernel and `hi.s` sit
  in the FAT12 volume's reserved sectors, so the volume stays a plain FAT12 disk.
- **The cursor is not drawn while a character is drawn.**  A flag is set while `con_putc` runs.  Without it, a process
  preempted inside `con_putc` would later leave a stray cursor at the old column.
- **The keys come from MAME's definitions.**  `keys.inc` was made from MAME 0.264's `ep64.cpp`.  The ISR scans the 10
  matrix rows at 50Hz, edge detected, into the key queue.  Shift gives the symbols printed on the keys; CTRL + a letter is
  a control character (CTRL + C = Break); LOCK toggles capitals; ERASE = backspace; the built-in joystick sends ESC [ A-D.
- **Checked against MAME's sources.**  Dave's page registers B0-B3, the 50Hz interrupt (A7, B4), port B5, Nick's LPT
  format and pointer (82, 83) and the EXDOS ports (10-13, 18) follow MAME 0.264's `ep64.cpp`, `dave.cpp`, `nick.cpp`
  and `exdos.cpp`.

## Running it

- `make ARCH=z80-enterprise run` opens MAME in a window (`tools/run.sh`), at the lowest priority (`nice -n 19`), with
  `-natural -sound none -video soft`.  `MAME_OPTS=""` gives MAME's defaults.  It needs `DISPLAY`.
- `run.sh` makes the stand-in ROMs when they are missing, and runs a copy of the disk, so the built image is never changed.
- MAME warns that the ROM checksums are wrong; that is expected.
- Keys: the host keys stand for the Enterprise keys at the same place; Shift + \ = |.  The joystick is the cursor keys.
  `-natural` is used so that a press shorter than a frame (as through VNC) is not lost.
- The batch test (`python3 python/test_z80_enterprise.py`) runs MAME with no window and `-nothrottle`, types through the
  natural keyboard (`python/test_z80_enterprise.lua`) and reads the screen from the text shadow.  `EP_SNAP=DIR` also
  saves a PNG of the last screen.  It runs on a copy of the disk.

## Open issues

Provisional (check first on a real machine):
- The keys, in particular the symbols with Shift, the joystick as cursor keys and ERASE.
- The sync and border blocks of the LPT: MAME only needs the VIRQ block to find the frame start; real Nick timing is not checked.
- Booting with the real EXOS / EXDOS ROMs, the WD1770 timing on a real drive, and the speed.

Known:
- It is not known whether it is fast enough for real use: the batch test runs MAME without throttling.
- A harder batch check of typing passes (double letters, typing in vi and saving), but typing by hand is not checked yet.

Not done: key repeat, DEL and the function keys, drives other than drive 0, the use of segments FE and FF.
