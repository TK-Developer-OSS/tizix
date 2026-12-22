# Amstrad CPC 6128 (arch/z80-amstradcpc/cpc6128)

tizix on an Amstrad CPC 6128: Z80 4MHz, 128KB RAM (configuration 1, both ROMs off), a 3" floppy (uPD765), 80x25 text on the mode 2 screen.
It runs on MAME 0.264 (`cpc6128`) to the shell, booted with `|CPM`; it also boots on Caprice32.  `python3 python/test_z80_amstradcpc.py` has 8 checks, which passed when the port was added.
It has never run on a real machine.

The port is the ZX Spectrum +3 port (`arch/z80-zxspectrum`) with the machine parts swapped: Amstrad made the +3, with the same floppy controller.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Disk image | `make ARCH=z80-amstradcpc` → `disks/cpc.dsk` | A "MV - CPC" DSK in "system format": 40 tracks, one side, 9 x 512B sectors (ids 0x41-0x49).  Sector 0 is the boot sector, then one 180KB FAT12 volume (359 sectors, `disks/fat.img`) whose reserved sectors hold the kernel and `hi.s`. |
| Boot | `boot.s` | `|CPM` makes AMSDOS read track 0 sector 0x41 to 0x0100 and jump there.  `boot.s` moves itself to 0x9000, selects RAM configuration 1 with both ROMs off, reads the kernel (64 sectors) to 0x0100 and `hi.s` (8 sectors) to 0xF000 by polling, and jumps to 0x0100. |
| Kernel start | `crt0.s` | Configuration 1, mode 2, ROMs off, IM 1, the fixed vectors; the rest is shared (`arch/common-z80`). |
| Screen and disk code | `hi.s` (at 0xF000) | Draw, clear a row, scroll, cursor, screen init (mode, colours, CRTC start), and the uPD765 driver.  Keeps an 80x25 text copy of the screen. |
| Console | `console.c`, `keys.inc` | Cursor and `ESC [ H/J/K`; scans the 10 matrix lines (through the PPI and the sound chip's port A) into a 128-character key queue.  The key tables are in `hi.s` at 0xFF00. |
| Disk | `diskio.c` | The FatFs side: FatFs sector s = physical sector s + 1.  Drive A only.  The motor is left on (port 0xFA7E). |
| Timer | `crt0.s` | The gate array's 300Hz interrupt: every 2nd one scans the keys (150Hz), every 6th one ticks (`TICK_HZ=50`). |
| Font | `font.inc` | The font of `arch/z80-zxspectrum`. |

Memory map:

| Address | Use |
| --- | --- |
| 0x0100-0x7FFF | Kernel |
| 0x8000-0xEFFF | Process blocks |
| 0xF000 | `hi.s` code (must end below 0xF290) |
| 0xF290-0xF30F | Key queue (128 bytes) |
| 0xF3E0-0xF3E7 | Disk variables |
| 0xF3F0-0xF3F4 | Draw arguments, saved SP |
| 0xF400 | Text shadow, 80x25 (read by the tests) |
| 0xFC00 | Font (96 x 8 bytes) |
| 0xFF00 | Key tables (unshifted, then shifted at 0xFF50) |

Block 7 (0xF000-0xFFFF) is not process memory.  Banks 4-6 are not used yet.

## Implementation notes

- **The screen is drawn from bank 7.**  Configuration 1 maps banks 0, 1, 2, 7.  The screen is bank 3, seen at 0x4000
  only in configuration 3 (banks 0, 3, 2, 7).  Bank 7 at 0xC000 is in both, so `hi.s` lives there: interrupts off,
  private stack, switch, draw, switch back.  The screen has no hardware scroll (CRTC start 0x3000 = 0xC000).
- **The disk driver is in `hi.s` too**, as on the +3: the kernel's C code is too big for the 0x8000 limit with it inside.
- **"End of cylinder" is success.**  The CPC has no terminal count line to the controller, so a transfer that ends at
  its last sector reports "end of cylinder".
- **The boot sector moves itself.**  AMSDOS loads it to 0x0100, where the kernel goes, so it copies itself to 0x9000 first.
- **No lost interrupts.**  The gate array keeps the request until it is taken, so a DI section only delays it.  Five of
  six interrupts only return.
- **Keys at 150Hz.**  Every second interrupt scans, edge detected, no repeat, so a short press or a quick double press
  is seen.  The keyboard table was checked against Caprice32's `src/keyboard.cpp`.
- **Keys.**  Shift gives the symbols printed on the keys, Control + a letter is a control character (Control + C =
  Break), Caps Lock toggles capitals, the cursor keys send `ESC [ A-D`, DEL = backspace.

## Running it

- `make ARCH=z80-amstradcpc run` (`DEVICE=cpc6128` is the default) opens MAME in a window at the lowest priority and
  types `|CPM` for you.  Do not press keys until the `[/root]#` prompt.
- ROMs: `cpc6128.rom` and `cpcados.rom` on MAME's rompath (e.g. `~/mame/roms/cpc6128/`).  Caprice32's
  `rom/cpc6128.rom` and `rom/amsdos.rom` are the same files.  They are not in this repository.
- `tools/run.sh` starts MAME with `-natural -sound none -video soft`.  With `-natural` each host key arrives as its
  character, so a press shorter than a frame (as through VNC) is not lost.
- `MAME_OPTS=""` gives MAME's defaults: the host keys then stand for the CPC keys at the same place, so the symbols are
  those of a CPC keyboard (Shift + 6 = `&`, Shift + 2 = `"`, the key right of P = `@`, with Shift `|`).
- Ctrl+C = Break.  Scroll Lock switches between the CPC keyboard and MAME's own keys (Tab = menu, Esc = quit).
- The disk is copied first; the repository's image is not changed.
- The test runs MAME with no window and types through MAME's natural keyboard (`python/test_z80_amstradcpc.lua`).
  `CPC_SNAP=DIR` also saves a PNG of the last screen.
- Caprice32 also boots the disk (`cap32 -a "|cpm<Enter>" DISK`), but it leaves a CPC key held down when Shift is
  released before a shifted key.

## Open issues

Provisional (check on a real machine):
- The key assignments come from MAME's key definitions, typed only on MAME.  Reports are wanted on the symbols and the
  cursor keys.
- The disk timing on a real drive.

Known:
- A harder batch check (double letters, typing in `vi` and saving, through the natural keyboard) passes; typing by hand
  after the key queue change is not checked yet (task #473).
- The header comment of `crt0.s` still says the keyboard scan runs at 50Hz; the code scans every second interrupt (150Hz).

Not done: key repeat, turning the disk motor off, banks 4-6, a second drive, real-hardware tests.
