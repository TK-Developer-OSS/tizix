# Amstrad PCW8256 (arch/z80-pcw/pcw8256)

tizix on an Amstrad PCW8256: Z80 3.4MHz, 256KB RAM in 16 banks of 16KB, a 3" floppy (uPD765), a 720x256 mono bitmap shown as 90x32 text.
It runs on MAME 0.264 (`pcw8256`) to the shell, with our own stand-in ROMs.  `python3 python/test_z80_pcw.py` passes 8/8, and typing the shell and `vi` in a MAME window was checked by hand with no lost keys.
It has never run with Amstrad's ROMs or on a real machine.  Whether it is fast enough for real use is not known.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Disk image | `make ARCH=z80-pcw` → `disks/pcw.dsk` | A "MV - CPC" DSK: 40 tracks, one side, 9 x 512B sectors (ids 0x41-0x49), the layout of `arch/z80-amstradcpc`.  Sector 0 is the boot sector, then one FAT12 volume (359 sectors) whose reserved sectors hold the kernel, `hi.s` and its font. |
| Stage 1 | `tools/stage1.s` | The PCW has no boot ROM; the printer controller hands the Z80 a short program.  Ours sets the uPD765 to non-DMA mode, reads the boot sector to 0x9000 (again until it reads cleanly) and jumps there. |
| Boot | `boot.s` | Reads the font (2 sectors) to bank 5 + 0x2000, `hi.s` (8 sectors) to 0xF000 in bank 7, the kernel (64 sectors) to 0x0100, and jumps to 0x0100. |
| Kernel start | `crt0.s` | Banks 0, 1, 2, 7 (ports F0-F3), IM 1, the fixed vectors; the rest is shared (`arch/common-z80`). |
| Screen, keyboard and disk code | `hi.s` (at 0xF000) | Draw, clear a row, scroll, cursor, init (roller RAM, video on), the uPD765 driver, and `kbread` (copies the 11 key lines).  Keeps a 90x32 text copy of the screen. |
| Console | `console.c`, `keys.inc` | Cursor and `ESC [ H/J/K`; decodes the key lines into a 128-character key queue.  `keys.inc` comes from MAME's key definitions. |
| Disk | `diskio.c` | The FatFs side, as the CPC port.  Drive A only.  The motor is left on. |
| Timer | `crt0.s` | The 300Hz interrupt: every 2nd one scans the keys (150Hz), every 6th one ticks (`TICK_HZ=50`). |
| Stand-in ROMs | `tools/mkroms.py` | `40026.ic701` (printer controller, 8041): an idle loop, with `stage1.s` at 0x300.  `40027.ic801` (keyboard controller, 8048): a small scanner.  Into `~/mame/roms/pcw8256`.  No Amstrad code. |
| Font | `font.inc` | The font of `arch/z80-zxspectrum`. |

Memory map:

| Address | Use |
| --- | --- |
| 0x0100-0x7FFF | Kernel |
| 0x8000-0xEFFF | Process blocks |
| 0xF000 | `hi.s` code (must end below 0xF290) |
| 0xF290-0xF30F | Key queue (128 bytes) |
| 0xF3C0-0xF3CA | Copy of the 11 key lines |
| 0xF3E0-0xF3E7 | Disk variables |
| 0xF3F0-0xF3F4 | Draw arguments, top row shown, saved SP |
| 0xF400 | Text shadow, 90x32 (read by the tests) |
| 0xFF40 | Key tables (shifted at 0xFF98) |

| Bank | Use |
| --- | --- |
| 0, 1, 2, 7 | The kernel's map at 0x0000, 0x4000, 0x8000, 0xC000 |
| 3 | Its top 16 bytes read as the keyboard; never mapped by the kernel |
| 4, 5 | The screen (mapped at 0x4000-0xBFFF only inside `hi.s`); the font is at 0xA000 of that map |
| 6 | The roller RAM (the line address table) |
| 8-15 | Not used yet |

## Implementation notes

- **The screen map.**  The screen is in banks 4 and 5, which the kernel does not map.  `hi.s` switches to banks
  0, 4, 5, 7 with interrupts off and a private stack, draws, and switches back.
- **A cell is 8 consecutive bytes.**  The video reads each scan line through the roller RAM.  With the line addresses
  laid out so, cell (r, c) is at 0x4000 + r * 720 + c * 8 in the screen map.
- **Scrolling moves the roller RAM start.**  Port F6 picks the entry shown on the top line: a scroll is F6 += 8 and
  clearing the new bottom row.
- **A new pulse is read from port F4.**  MAME holds the interrupt line for 100 us whatever the CPU does, so the ISR can
  be entered again for the same pulse.  Port F4 counts the pulses since it was last read; 0 means the same pulse.
- **Keys at 150Hz.**  Every second pulse scans, edge detected, no repeat, so a short press or a quick double press is seen.
- **The keyboard controller.**  Our 8048 scanner sends each of the 11 lines, inverted (1 = pressed), as 12 serial
  bits; the gate array keeps them at 0x3FF0 + line of bank 3.  `hi.s` copies them out.
- **The uPD765 needs SPECIFY with non-DMA first.**  It starts in DMA mode, which the PCW does not wire.  Its interrupt
  is routed to neither INT nor NMI; the disk code polls.
- **Keys.**  Shift gives the printed symbols; Alt is Control (Alt + C = Break); Caps Lock toggles capitals; DEL< =
  backspace; the cursor keys send `ESC [ A-D`.  The PCW has no `|` `\` `^` `~` `` ` `` keys: Extra + `/ # 6 - [` give them
  (our choice).
- **Checked on MAME 0.264 (its `pcw.cpp` source):** the bank ports F0-F3, the roller RAM coding (F5, F6), video on (F7),
  system control F8 (motor, uPD765 interrupt routing), the interrupt count F4, the keyboard controller's serial format.

## Running it

- `make ARCH=z80-pcw run` (`DEVICE=pcw8256` is the default) opens MAME in a window at the lowest priority.  It needs
  `DISPLAY`; tizix boots from the disk by itself.
- `tools/run.sh` and the test run `tools/mkroms.py` when `~/mame/roms/pcw8256/40026.ic701` is missing.  MAME warns
  about wrong checksums; that is expected.
- MAME starts with `-natural -sound none -video soft`.  With `-natural` each host key arrives as its character, so a
  press shorter than a frame (as through VNC) is not lost.  `MAME_OPTS=""` gives MAME's defaults.
- With positional keys the host keys stand for the PCW keys at the same place: Alt = the PCW's Alt (Control),
  Home = Extra (Extra + `/` = `|`).
- On MAME, our stand-in printer ROM is how the boot starts: MAME copies 0x300-0x3FF of it to RAM 0x0002 at reset, in
  place of the 8041's hand-over.
- The disk is copied first; the built image is not changed.
- The test presses MAME's key lines directly (the map is made from `keys.inc`) and runs without throttling.
  `PCW_SNAP=DIR` also saves a PNG of the last screen.

## Open issues

Provisional (check on a real machine):
- The Extra + key symbols stand in for the missing keys (`|` `\` `^` `~` `` ` ``): kept as they are for now, since vi does not need them (task #459).  The cursor keys were checked on MAME (2026-12-22).
- Whether Amstrad's boot ROM starts the disk; on MAME our stand-in ROM copies the boot program instead.
- The uPD765 timing on a real drive, and whether it is fast enough to use.

Known:
- The header comment of `crt0.s` still says the keyboard scan runs at 50Hz; the code scans every second pulse (150Hz).
- The comment at the top of `tools/run.sh` describes positional keys, while its default is `-natural`.

Not done: key repeat, banks 8-15, real-hardware tests.
