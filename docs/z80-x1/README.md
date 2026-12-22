# Sharp X1turbo (arch/z80-x1/x1turbo)

tizix on a Sharp X1turbo: Z80 4MHz, 64KB RAM, a built-in Z80 CTC, text VRAM in I/O space (40x25), a 2D floppy (MB8877).
It runs on MAME 0.264 (`x1turbo`) to the shell, with our own stand-in ROMs, and `python3 python/test_z80_x1.py` passes 8/8.
It has never run with Sharp's IPL ROM or on a real machine.  Whether it is fast enough for real use is not known.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Disk image | `make ARCH=z80-x1` → `disks/tizix.2d` | A raw 2D image: 40 cylinders x 2 sides x 16 x 256B (320KB).  Disk sector 0 = the IPL record, 1 = unused, 2 on = one FAT12 volume (639 x 512B, `disks/fat.img`) with the kernel in its reserved sectors (`mkdisk.py`). |
| Boot | the IPL ROM | Reads the IPL record, loads the kernel (127 sectors from disk sector 6) to 0x0100 and runs it. |
| Kernel start | `crt0.s` | Switches the IPL ROM off (any OUT to 0x1Exx) in case the IPL has not; then all 64KB is RAM.  IM 2 with I = 0 and the table word at 0x00F0; the rest is shared (`arch/common-z80`). |
| Console | `console.c` | Characters at I/O 0x3000, attributes at 0x2000 (set once to 0x07, white).  `ESC [ H/J/K`, CR, LF, BS.  Keys from the sub CPU into a 128-character key queue. |
| Disk | `diskio.c` | MB8877 at 0x0FF8-0x0FFC, polled, interrupts off for each 256B sector.  A FatFs sector is two disk sectors.  Drive 0 only. |
| Timer | `crt0.s` | CTC channel 0 (0x1FA0), prescaler 256, time constant 156: about 100Hz at 4MHz.  `TICK_HZ=100`. |
| Stand-in ROMs | `tools/mkroms.py`, `tools/ipl.s` | Our own `ipl.x1t` (a minimal IPL), the 8x8 font of the ZX/CPC ports (`fnt0808_turbo.x1`, `ank.fnt`), and empty kanji ROMs, into `~/mame/roms/x1turbo`.  No Sharp code or data. |

Memory map:

| Address | Use |
| --- | --- |
| 0x00F0 | IM 2 table word (CTC channel 0, vector 0xF0) |
| 0x0100-0x7FFF | Kernel (396 bytes free under 0x8000) |
| 0x8000-0xEFFF | Process blocks |
| 0xF000-0xF07F | Key queue (128 bytes) |

Block 7 (0xF000-0xFFFF) is not process memory (`MEMCHK_TOP_H = 0xF0`).  The layout follows `arch/z80-trs80`.

IPL record (disk sector 0, provisional layout): +0x00 = 0x01 (bootable), +0x01 name (13 bytes), +0x12 size,
+0x14 load address, +0x16 exec address, +0x1E start sector (256B units).

## Implementation notes

- **Text VRAM is in I/O space.**  Writes go through 16-bit port numbers in BC (an IN / OUT loop).  Scrolling moves only
  the characters; the attributes are set once.
- **The keyboard is the sub CPU.**  Command 0xE6 at I/O 0x1900 returns a status byte and the key's ASCII code
  (0 = none).  Port B of the 8255 (0x1A01): bit 6 = the sub CPU is busy, bit 5 = no byte to read.  It is polled from
  the timer ISR every 4th tick (25 times a second); a new code is a new key.
- **Cursor keys.**  Codes 0x1C-0x1F (right, left, up, down) become `ESC [ C/D/A/B`.  The codes are a guess.
- **A 2D sector is moved in assembly.**  A byte comes every 32 us; a C loop lost data.
- **The 8255 mode set clears port C.**  Port C bit 5 = 0 puts the X1 in the simultaneous graphics write mode: every OUT
  goes to graphics VRAM until the next IN.  So `tools/ipl.s` does one IN after the mode set.
- **Our IPL.**  It sets the 8255 and the CRTC for 40x25, clears text, attribute and kanji VRAM, reads the IPL record,
  loads the kernel, switches the ROM off and jumps.  Writes under the ROM (0x0000-0x7FFF) go to RAM.
- **Why the X1turbo.**  The plain X1 has no CTC, so it has no timer interrupt for preemption and is not a target.
- **Checked on MAME 0.264 (its x1 driver source):** the FDC ports and drive select (bit 7 motor, bit 4 side), the sub CPU
  key protocol, the CTC timer, text VRAM at 0x3000 and attributes at 0x2000.

## Running it

- `make ARCH=z80-x1 run` (`DEVICE=x1turbo` is the default) opens MAME in a window at the lowest priority (`nice -n 19`).
  It needs `DISPLAY`; `MAME` = the binary.
- `tools/run.sh` and the test run `tools/mkroms.py` when `~/mame/roms/x1turbo/ipl.x1t` is missing.  MAME warns about
  wrong checksums; that is expected.  Do not publish dumped Sharp ROMs.
- MAME starts with `-natural -sound none -video soft`.  With `-natural` each host key arrives as its character, so a
  press shorter than a frame (as through VNC) is not lost.  `MAME_OPTS=""` gives MAME's defaults.
- Wait for the `[/root]#` prompt before typing.  Scroll Lock switches between the X1 keyboard and MAME's own keys
  (Tab = menu, Esc = quit).
- The disk is copied first; the built image is not changed.
- The test runs MAME without a window and without throttling, and types through the natural keyboard
  (`python/test_z80_x1.lua`).  `X1_SNAP=DIR` also saves a PNG of the last screen.
- A windowed run on our PC was too slow to judge the real speed.

## Open issues

Provisional (needs Sharp's IPL or a real machine):
- The IPL record layout: our IPL follows it, but it was written from memory, not checked against Sharp's IPL.
- Whether Sharp's IPL switches its ROM off before jumping (`crt0.s` does it again) and leaves the CRTC in 40x25.
- The keys, in particular the cursor key codes 0x1C-0x1F (not tried yet).
- The MB8877 timing on a real drive, and the speed.

Known:
- A harder batch check (double letters, typing in `vi` and saving, through the natural keyboard) passes; typing by hand
  after the key queue change is not checked yet (task #473).
- The kernel has only 396 bytes free under 0x8000.

Not done: the cursor, key repeat, 80 columns, a D88 image, the plain X1.
