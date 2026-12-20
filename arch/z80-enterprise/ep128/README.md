# arch/z80-enterprise/ep128 - Enterprise 128

tizix on an Enterprise 128 (Z80 4MHz, 128KB RAM, Dave paging and timers, Nick video, EXDOS card: WD1770 and a 3.5"
720KB drive).

**Status: boots to the shell on MAME (`ep128 -exp exdos`) with our own stand-in ROMs; `python3
python/test_z80_enterprise.py` passes 8/8 (pipes, redirection, `ls /bin` scrolling, keys through MAME's natural
keyboard).  Never run with the real EXOS / EXDOS ROMs or on a real machine.  Whether it is fast enough for real use is
not known: the batch test runs MAME without throttling.**

**[HELP] Reports from real Enterprise 64 / 128 owners wanted.**  This port has only run on MAME with our own stand-in ROMs, so these points can only be checked on a real machine: (1) the keys, in particular the symbols with Shift, the joystick as cursor keys and ERASE; (2) the sync and border blocks of the line parameter table (real Nick timing; MAME only needs the VIRQ block); (3) booting with the real EXOS / EXDOS ROMs, the WD1770 timing on a real drive, and the speed.  If you try it, please open an issue with what works and what does not.

- `make ARCH=z80-enterprise` (or `make ARCH=z80-enterprise DEVICE=ep128`) builds `disks/ep128.img`, a raw 720KB disk
  (80 cylinders, 2 sides, 9 x 512B, ids 1-9; MAME's "ep64" format).
- ROMs: `tools/mkroms.py ~/mame/roms/ep128` makes them, all ours: the system ROM (`tools/exos.s`: maps RAM, loads
  hi.s and the kernel with the WD1770) and an empty EXDOS ROM.  MAME warns about wrong checksums; that is expected.
  We do not read a boot sector: disk sector 0 is unused, the FAT12 volume starts at sector 1 and its reserved sectors
  hold the kernel and hi.s (the layout of arch/z80-amstradcpc).
- Files: `crt0.s` (Dave's 50Hz interrupt), `hi.s` (screen code, LPT, font, key tables, text shadow), `console.c`
  (cursor, ESC parsing, keyboard scan through port B5), `diskio.c` (the WD1770, after arch/z80-x1), `mkdisk.py`,
  `keys.inc` (from MAME's key definitions).  `font.inc` is the font of arch/z80-zxspectrum.
- Memory: kernel 0x0100-0x7FFF, process blocks 0x8000-0xEFFF (RAM segments F8-FB).  0xF000 and up is hi.s.  The
  screen is video RAM segment FC (2-colour PIXEL mode, 640 x 200), the line parameter table segment FD; both are mapped
  only inside hi.s.  Scrolling rewrites the 25 text blocks' addresses.  Segments FE and FF are not used yet.
- Keys: Shift, CTRL (CTRL + C = Break), LOCK (capitals), ERASE = backspace, the built-in joystick = cursor keys.
- `make ARCH=z80-enterprise run` opens MAME in a window at the lowest priority (`tools/run.sh`). `tools/run.sh` starts MAME with `-natural` (each host key arrives as its character, so a press shorter than a frame, as through VNC, is not lost) and `-sound none -video soft`; `MAME_OPTS=""` gives MAME's defaults.
- Typing: the keys are read at 50Hz, edge detected, into a 128-character key queue at 0xF290. A harder batch check (double letters, typing in vi and saving, through MAME's natural keyboard) passes; not yet checked by hand (task #473).
- 80 x 25 text, no key repeat, no real-hardware test.

Checked on MAME 0.264 (its ep64.cpp, dave.cpp, nick.cpp and exdos.cpp sources): Dave's page registers B0-B3, the
50Hz interrupt (A7, B4), the keyboard port B5, Nick's LPT format and pointer (82, 83), the EXDOS ports (10-13, 18).
Provisional: the sync and border blocks of the LPT (MAME only needs the VIRQ block to find the frame start; real Nick
timing is not checked), and the joystick as cursor keys.
