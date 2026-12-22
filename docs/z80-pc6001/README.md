# NEC PC-6001mkII / PC-6601 (arch/z80-pc6001/mk2)

tizix on a PC-6001mkII (or PC-6601): Z80 4MHz, 64KB RAM, N60 32x16 text, cassette tape.  The file system is read only, from the tape.
It runs on MAME (`pc6001mk2`) to the shell, with our own stand-in ROMs, and `python3 python/test_z80_pc6001.py` passes 8/8.
It has never run on a real machine; a real machine would first need a loader read with CLOAD (not written yet).

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Tape | `make ARCH=z80-pc6001` → `disks/tizix.p6` | The tape as the bytes the sub CPU hands over (MAME's `cart2`, the `.p6` form; `tools/mktape.py`). The kernel in 512-byte blocks, then the sectors in use of the FAT volume (`disks/fat.img`), then an end block. On a real tape they would be recorded at 1200 baud. |
| Boot | `tools/p6rom.s` | Our stand-in BASIC ROM reads the kernel blocks to 0x0100, maps RAM over itself and jumps there. The volume's blocks are skipped. On a real machine a loader read with CLOAD would have to do this: not written. |
| Kernel start | `crt0.s` | Maps all 64KB to RAM (0xF0 / 0xF1 = 0xDD, 0xF2 = 0xFF), IM 2 with I = 0x7E, the vector table; the rest is shared with the other Z80 ports (`arch/common-z80`). `src/kernel.c` leaves IM 2 on for this port. |
| Console | `console.c` | The N60 screen in RAM at 0xE000 (attributes, then the characters at 0xE200). Each key comes from the sub CPU by interrupt (code at port 0x90) into a 128-character key queue. |
| Disk | `diskio.c`, `fsro.c` | Sectors from the tape; FatFs built read only (`FF_FS_READONLY=1`; writes fail with "write protected"). |
| Timer | `crt0.s` | The sub CPU timer, vector 0x06: 1950Hz / (port 0xF6 + 1) = 97.5Hz. `TICK_HZ=100`. |
| Stand-in ROMs | `tools/mkroms.py`, `tools/p6rom.s` | Our own `basicrom.62`, `cgrom60.62` / `cgrom60m.62` (our 8x8 font in 16-byte cells, ASCII) and empty `voicerom.62` / `kanjirom.62`, into `~/mame/roms/pc6001mk2`. No NEC code or data. |
| Floppy draft | `boot.s`, `mkdisk.py` | An unrun draft of a floppy boot (PC-6031), not built, kept for a later floppy port. MAME's `pc6001mk2` has no floppy. |

Interrupt vectors (IM 2):

| Vector | Source |
| --- | --- |
| 0x02 / 0x14 | A key / a function key (code at port 0x90) |
| 0x06 | The timer |
| 0x08 | A byte from the tape (port 0x90) |
| 0x12 | The end of the tape |

Memory map:

| Address | Use |
| --- | --- |
| 0x0100-below 0x6000 | Kernel (200 x 128B loaded, 50 tape blocks) |
| 0x7000 | Copy of the FAT sector |
| 0x7200-0x77FF | The last three sectors read |
| 0x7800 | Key queue (128 bytes) |
| 0x7E00 | IM 2 vector table (I = 0x7E) |
| 0x7F00 | Tape byte ring |
| 0xA000-0xDFFF, 0xF000-0xFFFF | Process blocks (blocks 2-5 and 7, 4KB each, counted from 0x8000) |
| 0xE000-0xEFFF | N60 text VRAM (block 6, reserved) |

A pipe needs three process blocks besides the shell.

## Implementation notes

- **The tape comes through the sub CPU.**  The sub CPU (an 8049) reads the tape and hands the main CPU one byte at a
  time by interrupt.  Port 0xB0 bit 3 is PLAY / STOP.  The bytes go into a ring at 0x7F00.
- **Our own block format.**  A block = 'T' 'Z' 0xA5, the sector (low byte first), 512 bytes, a 16-bit sum.  Only the
  sectors in use are on the tape, in lookup order: the boot sector, the FAT, the directories, then the files.
- **A read hunts forward.**  It plays the tape and waits for its sector.  At the end it shows REWIND at the top right
  and plays again (MAME rewinds the tape by itself at its end).
- **Caching against tape passes.**  The FAT sector and the last three sectors read are kept in RAM, as on the MZ-700 port.
- **No task switch during a read.**  While a read goes on, the timer vector points at a handler that only counts the
  tick.  MAME stops the timer while the tape plays anyway, so the clock stands still then.
- **A second sign of the end of the tape.**  About 1.5 s without a byte also counts as the end.  MAME's keyboard
  emulation can replace the 0x12 vector with a key vector; `console.c` drops that key while a read goes on.
- **Few commands on the tape.**  Each file on the tape costs reading time, so the volume keeps only the commands in
  `mkfatdisk.sh` KEEP (sh, driver, ls, cat, echo, wc, grep, head, tail, uptime, uname, free, df, date, rsyslog).
  `/etc/rc` has no `hwclock`: there is no clock chip.
- **Keys.**  Letters come in upper case, lower case with SHIFT or CAPS, as MAME's sub CPU gives them.  The cursor keys
  become ESC [ A-D.  MAME's keyboard has no `| > < { } \ ~ ` _`: F1-F5 give `| > < { }`, SHIFT F1-F5 give
  `\ ~ ` _` and Ctrl+C (`fkeys[]` in `console.c`, provisional).

## Running it

- `tools/run.sh [TAPE.P6]` opens MAME in a window, at the lowest priority (`nice -n 19`), with
  `-sound none -video soft`.  `MAME_OPTS=""` gives MAME's defaults.  It needs `DISPLAY`.  It makes the stand-in ROMs
  when they are missing; MAME warns about wrong checksums, which is expected.
- **No `-natural`.**  MAME's PC-6001 natural keyboard has no lower case and no Enter, and sends Esc as RETURN.  The
  sub CPU reads the keys about 250 times a second, so even a one-frame press (as through VNC) is seen.
- **It is slow.**  The tape gives 100 bytes a second: the kernel takes about 4 minutes to load, and each command costs
  about one pass of the tape (11 minutes of tape time).  F10 (MAME's throttle on / off) goes faster.
- Wait for the `[/root]#` prompt before typing.
- The batch test (`python3 python/test_z80_pc6001.py`) runs MAME with no window and `-nothrottle`.  Its Lua script
  presses the keys one by one and reads the N60 VRAM.  The write test expects a failure, as the volume is read only.
  `P6_SNAP=DIR` also saves a PNG of the last screen.  Its time limit is 90 minutes.

## Open issues

Provisional (check first on a real machine or with the manual):
- A loader for a real machine, read with CLOAD from BASIC (not written).  The boot sequence of the real ROM would help.
- The tape speed of a real sub CPU (MAME: 100 bytes a second), and how a real deck is started and stopped (only
  MAME's PLAY / STOP latch is used).
- Whether port 0x90 needs an acknowledge on a real machine.
- The keys, in particular lower case with SHIFT / CAPS, and the function key aliases for the missing symbols.

Known:
- It is not known whether the speed is practical: every command costs about one pass of the tape.
- The clock stands still while the tape plays (MAME stops the timer then).
- Typing passes a batch check (one-frame presses, double letters) but is not checked by hand yet.

Not done: writing (a tape is read only here), the floppy (PC-6031), the cursor, key repeat, the N66 (40x20) screen.
The original PC-6001 (16KB, no RAM over the ROM) is not a target.
