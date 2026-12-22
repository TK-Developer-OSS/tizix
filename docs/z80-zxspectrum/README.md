# ZX Spectrum +3 (arch/z80-zxspectrum/plus3)

tizix on a ZX Spectrum +3: Z80 3.5MHz, 128KB RAM used as all-RAM configuration 0, a 3" floppy (uPD765), and a 256x192 bitmap screen with no text mode.
It runs on MAME 0.264 (`specpls3`) to the shell.  `python3 python/test_z80_zxspectrum.py` is the regression test (14 checks: symbols, the arrow keys, `vi`, a background job).
It has never run on a real machine.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Disk image | `make ARCH=z80-zxspectrum` → `disks/disk3.dsk` | A "MV - CPC" DSK: 40 tracks, one side, 9 x 512B sectors (ids 1-9).  Sector 0 is the boot sector, then one FAT12 volume (359 sectors, `disks/fat.img`) whose reserved sectors hold the kernel and `hi.s` (`mkdisk.py`, `mkfatdisk.sh`). |
| Boot | `boot.s` | The +3 ROM Loader reads track 0 sector 1 to 0xFE00 and calls 0xFE10.  `boot.s` switches to all-RAM configuration 0, reads the kernel (64 sectors) to 0x0100 and `hi.s` (6 sectors) to 0xF000 with the uPD765 polled, and jumps to 0x0100. |
| Kernel start | `crt0.s` | Configuration 0, the motor bit kept on, IM 1, the fixed vectors at 0x0038; the rest is shared with the other Z80 ports (`arch/common-z80`). |
| Screen and disk code | `hi.s` (at 0xF000) | Draws characters, clears and moves rows, the cursor, and the uPD765 driver (one command for the sectors wanted on one track).  Keeps a 32x24 text copy of the screen. |
| Console | `console.c` | Cursor, `ESC [ H/J/K`, CR, LF, BS; calls into `hi.s`.  Scans the keyboard (8 half-rows on port 0xFE) into a 128-character key queue. |
| Disk | `diskio.c` | The FatFs side: FatFs sector s = physical sector s + 1.  Drive A only (`/dev/fda` and `/dev/fdb` are both drive A). |
| Timer | `crt0.s` | The 50Hz frame interrupt (IM 1, no acknowledge).  `TICK_HZ=50`. |
| Font | `font.inc`, `tools/genfont.py` | The 5x7 font of `arch/z80-ti84plus`, made into 8x8 cells. |
| MAME helper | `tools/mamezx.lua`, `tools/run.sh` | Boots the disk on MAME and translates the host keys (see Running it). |

Memory map:

| Address | Use |
| --- | --- |
| 0x0100-0x7FFF | Kernel |
| 0x8000-0xEFFF | Process blocks (about 28KB for processes) |
| 0xF000 | `hi.s` code (must end below 0xF290) |
| 0xF290-0xF30F | Key queue (128 bytes) |
| 0xF3E0-0xF3E8 | Disk variables (track, id, op, buffer, result, count) |
| 0xF3F0-0xF3F6 | Draw arguments, saved SP, the motor bit |
| 0xF400 | Text shadow, 32x24 (read by the tests) |
| 0xF800 | Font |
| 0xFE00 | Boot sector, until the kernel runs |

Block 7 (0xF000-0xFFFF) is not process memory (`MEMCHK_TOP_H = 0xF0`).

## Implementation notes

- **The screen is drawn from the top 4KB.**  Configuration 0 shows banks 0, 1, 2, 3; the screen is bank 5, seen only
  at 0x4000 in configuration 2 (banks 4, 5, 6, 3).  Bank 3 at 0xC000 is in both, so `hi.s` lives there.  It turns
  interrupts off, takes a private stack, switches, draws and switches back.
- **The disk driver is in `hi.s` too.**  The kernel's C code has no room left under 0x8000 with it inside.
- **The boot sector checksum.**  The Loader wants the 512 bytes to add up to 3 mod 256; `mkdisk.py` fixes the last byte.
- **Several sectors in one command.**  A sector costs a turn of the disk, so `diskio.c` asks for all the sectors wanted
  on one track at once.  `boot.s` retries a read while the drive is still spinning up; `hi.s` repeats Sense Interrupt
  Status until a seek ends and takes "end of cylinder" as success.
- **Keys are polled in the idle loops too.**  The ZX frame interrupt is a short pulse (about 32 T-states), lost whenever
  it falls inside a DI section.  `con_rx_ready` and `con_getc` poll the keys (one IN of all rows, a full scan only when
  something changed).  The idle path waits for the next frame with `ei; halt`, so the clock and preemption keep going.
- **No stray cursor.**  `show_cursor` does not draw while `con_putc` runs; a process preempted mid-output would
  otherwise leave a cursor cell behind.
- **Keys.**  Edge detected, no repeat.  Symbol Shift gives the symbols on the keycaps (`| \ { } [ ] ~ ^ _` are Symbol
  Shift + `S D F G Y U A H 0`).  Caps Shift + 5 6 7 8 = cursor keys, Caps Shift + 0 = backspace, Caps Shift + Space
  (BREAK) = Esc, both shifts + a letter = a control character (with C: Break).
- **`vi` for 32 columns.**  Built with `TCOLS=31 VI_NO_NAME`: 31 columns written (the last would scroll), no file name
  on the status line.
- **The motor bit.**  `hi.s` keeps the motor bit (0xF3F6) in every write to port 0x1FFD.

## Running it

- `make ARCH=z80-zxspectrum run` (`DEVICE=plus3` is the default) opens MAME in a window.  It needs `DISPLAY`;
  `MAME` = the binary.
- ROMs: `40092.ic7` and `40093.ic8` on MAME's rompath, e.g. `~/mame/roms/specpls3/`.  ZEsarUX's `p2a40.rom` is the two
  of them (its first and second 32KB).  They are not in this repository.
- **MAME's +3 Loader does not boot from the disk.**  `tools/mamezx.lua` does its part: at frame 150 it puts the boot
  sector at 0xFE00 and runs it at 0xFE10.
- **The keyboard is taken over by `tools/mamezx.lua`.**  MAME maps host keys one to one onto Spectrum keys, and its
  natural keyboard cannot type `| { } [ ] ~ \`.  Each host key press becomes the character it gives on the host
  keyboard (`TZ_KBD=jp`, the default, or `us`), typed as the Spectrum keys that give it.  Each key is held until tizix
  has scanned it, so nothing is lost while the disk code has interrupts off.
- Keys in MAME: Esc = BREAK (Esc), the arrow keys, Backspace, Ctrl + letter (Ctrl+C = Break).  Alt + a key = Symbol
  Shift + that key, for keys MAME cannot see on a Japanese keyboard: `|` = Alt+S, `\` = Alt+D, `_` = Alt+0.
- Scroll Lock gives MAME's own keys back (Tab = menu, Esc = quit).
- The disk is copied first; the repository's image is not changed.
- The disk timing is real: booting takes about 20 seconds and starting `vi` about 10, as on a real +3.
- The test runs MAME with no window at nice 19, with the same key translation; `ZX_V=1` prints every screen.

## Open issues

Provisional (check on a real machine):
- The key assignments come from MAME's key definitions, typed only on MAME.  Reports are wanted on the Symbol Shift
  characters, the Caps Shift cursor keys and BREAK.
- Boot with the real +3 Loader (on MAME, `mamezx.lua` stands in for it), and the disk timing on a real drive.

Known:
- Not checked by hand yet after the key queue and idle polling change (task #473).
- The 180KB disk has about 18KB left after the commands.
- `arch/z80-zxspectrum/Makefile` and a comment in `plus3/Makefile` still say ZEsarUX; the port now runs on MAME.

Not done: key repeat, more than 32 columns, turning the disk motor off, a second drive, real-hardware tests.
