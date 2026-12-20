# arch/z80-x1/x1turbo - Sharp X1turbo

tizix on a Sharp X1turbo (Z80 4MHz, 64KB RAM, built-in Z80 CTC, text VRAM in I/O space, 2D floppy).

**Status: boots to the shell on MAME (`x1turbo`) with our own stand-in ROMs; `python3 python/test_z80_x1.py` passes
8/8 (pipes, redirection, `ls /bin` scrolling, keys through MAME's natural keyboard).  Never run with Sharp's IPL ROM or on a
real machine.  Whether it is fast enough for real use is not known: the batch test runs MAME without throttling, and a
windowed run on our PC was too slow to judge.**

**[HELP] Reports from real X1turbo owners wanted.**  This port has only run on MAME with our own stand-in ROMs, so these points can only be checked on a real machine: (1) the keys, in particular the cursor key codes (0x1C-0x1F are a guess); (2) the IPL record layout (written from memory, not checked against Sharp's IPL), whether Sharp's IPL switches its ROM off and leaves the CRTC in 40x25; (3) the MB8877 timing on a real drive, and the speed.  If you try it, please open an issue with what works and what does not.

- ROMs: `tools/mkroms.py ~/mame/roms/x1turbo` makes them, all ours: `tools/ipl.s` (a minimal IPL that reads the IPL
  record and loads the kernel, see below), the 8x8 font of the ZX/CPC ports, empty kanji ROMs.  MAME warns about wrong
  checksums.  The test runs it when `ipl.x1t` is missing.  Sharp's IPL ROM is not used; do not publish dumped ROMs.

- `make ARCH=z80-x1` builds `disks/tizix.2d` (raw 2D, 320KB).
- Boot: the IPL ROM reads the IPL record (disk sector 0) and loads 127 sectors from sector 6 to 0x0100, then runs 0x0100.  `crt0.s` switches the IPL ROM off (OUT 0x1Exx) in case the IPL has not.
- Memory: all RAM after the ROM is off.  Layout as `arch/z80-trs80`: kernel 0x0100-0x7FFF, blocks from 0x8000, block 7 unused.  The IM 2 table word is at 0x00F0.
- Timer: CTC channel 0 (0x1FA0), prescaler 256, time constant 156: about 100Hz at 4MHz.  `TICK_HZ=100`.
- Screen: 40x25 text, characters at I/O 0x3000, attributes at 0x2000.  Keyboard: the sub CPU, command 0xE6, polled 25 times a second.
- Typing: each key from the sub CPU goes into a 128-character key queue at 0xF000 (block 7, not process memory). `tools/run.sh` starts MAME with `-natural` (each host key arrives as its character, so a press shorter than a frame, as through VNC, is not lost) and `-sound none -video soft`; `MAME_OPTS=""` gives MAME's defaults. A harder batch check (double letters, typing in vi and saving, through MAME's natural keyboard) passes; not yet checked by hand (task #473).
- Disk: MB8877 at 0x0FF8-0x0FFC.  Disk sector 0 = IPL record, 1 unused, 2 on = one FAT12 volume with the kernel in its reserved sectors.
- Kernel: 396 bytes free under 0x8000.

Checked on MAME 0.264 (its x1 driver source): the FDC ports and drive select (bit 7 motor, bit 4 side), the sub CPU
key protocol (0xE6, port B bit 5 = data ready), the CTC timer, text VRAM at 0x3000 / attributes at 0x2000.  Learned on
the way: the 8255 mode set clears port C, and port C bit 5 = 0 puts the X1 in the simultaneous graphics write mode (every
OUT goes to graphics VRAM until the next IN), so the IPL does one IN after the mode set; and a 2D sector must be moved
in assembly (a byte every 32us; the C loop lost data).

Still provisional (needs Sharp's IPL or a real machine):
- The IPL record layout (`mkdisk.py`: flag, name, size at +0x12, load +0x14, exec +0x16, start sector +0x1E): our IPL
  follows it, but it was written from memory, not checked against Sharp's IPL.  Whether Sharp's IPL switches its ROM off
  before jumping (`crt0.s` does it again) and leaves the CRTC in 40x25.
- The cursor key codes 0x1C-0x1F (not tried yet).

Not done: the cursor, key repeat, 80 columns, a D88 image.  The plain X1 has no CTC, so it has no timer interrupt and is not a target.
