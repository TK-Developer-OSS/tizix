# arch/z80-samcoupe/samcoupe - SAM Coupe

tizix on a SAM Coupe (Z80 6MHz, 512KB RAM in 32 pages of 16KB, ASIC paging, mode 3 screen, WD1772 floppy).

**Status: boots to the shell on MAME (`samcoupe`) with our own stand-in ROM; `python3 python/test_z80_samcoupe.py`
passes 8/8 (pipes, redirection, `ls /bin` scrolling; keys pressed on MAME's key matrix).  Never run with the real SAM
ROM or on a real machine.  Whether it is fast enough for real use is not known: the batch test runs MAME without
throttling.**

**[HELP] Reports from real SAM Coupé owners wanted.**  This port has only run on MAME with our own stand-in ROMs, so these points can only be checked on a real machine: (1) the keys, in particular the Shift and Symbol characters, Symbol + INV = `|` and the cursor keys; (2) booting with the real SAM ROM, the WD1772 timing on a real drive; (3) how much the clock runs slow (the short frame interrupt is lost under DI), and the speed.  If you try it, please open an issue with what works and what does not.

- `make ARCH=z80-samcoupe` (or `make ARCH=z80-samcoupe DEVICE=samcoupe`) builds `disks/sam.mgt`, an MGT image (800KB:
  80 cylinders, 2 sides, 10 x 512B, ids 1-10).
- ROM: `tools/mkroms.py ~/mame/roms/samcoupe` makes `rom31.z5` (MAME's default BIOS entry) from `tools/samrom.s`: maps
  RAM, loads hi.s and the kernel with the WD1772.  MAME warns about a wrong checksum; that is expected.  We do not read
  a boot sector: disk sector 0 is unused, the FAT12 volume starts at sector 1 and its reserved sectors hold the kernel
  and hi.s (the layout of arch/z80-amstradcpc).
- Files: `crt0.s` (the 50Hz frame interrupt), `hi.s` (screen code, font, key tables, text shadow), `console.c`
  (cursor, ESC parsing, keyboard scan through ports FE and F9), `diskio.c` (the WD1772, after arch/z80-enterprise),
  `mkdisk.py`, `keys.inc` (from MAME's key definitions).  `font.inc` is the font of arch/z80-zxspectrum.
- Memory: kernel 0x0100-0x7FFF, process blocks 0x8000-0xEFFF (pages 0-3).  0xF000 and up is hi.s.  The screen is
  pages 4-5 (mode 3, 512 x 192, mapped at 0x0000 only inside hi.s).  Scrolling copies 23KB (no hardware scroll).
  Pages 6-31 are not used yet.
- Keys: Shift, Symbol, CTRL (CTRL + C = Break), CAPS, DELETE = backspace, the cursor keys.  MAME gives the SAM no `|`:
  Symbol + INV = `|` (our choice, provisional).
- `make ARCH=z80-samcoupe run` opens MAME in a window at the lowest priority (`tools/run.sh`). `tools/run.sh` starts MAME with `-natural` (each host key arrives as its character, so a press shorter than a frame, as through VNC, is not lost) and `-sound none -video soft`; `MAME_OPTS=""` gives MAME's defaults.
- Typing: the frame interrupt is a short pulse that is lost while code runs with DI (drawing, the disk), so besides the 50Hz scan the keys are polled in the idle loops and after each character drawn; edge detected, into a 128-character key queue at 0xF290. Checked by hand on MAME (TK, 2026-12-20: accepted, a little sluggish).
- 64 x 24 text, no key repeat, no real-hardware test.
- Known: the frame interrupt is a pulse of about 20us and is lost while interrupts are off (a scroll, a disk sector),
  so the clock runs slow (`uptime` showed 5 seconds where the other ports show about 12 for the same test).

Checked on MAME 0.264 (its samcoupe.cpp and drive/floppy.cpp sources): LMPR / HMPR / VMPR, mode 3's layout, the CLUT
port, the keyboard ports, the WD1772 ports with the side on address bit 2, the MGT layout.
