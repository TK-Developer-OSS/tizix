# arch/z80-pcw/pcw8256 - Amstrad PCW8256

tizix on an Amstrad PCW8256 (Z80 3.4MHz, 256KB RAM in 16 banks of 16KB, uPD765 floppy, 720 x 256 mono bitmap).

**Status: boots to the shell on MAME (`pcw8256`) with our own stand-in ROMs; `python3 python/test_z80_pcw.py` passes
8/8 (pipes, redirection, `ls /bin` scrolling; keys pressed on MAME's key lines).  Never run with Amstrad's ROMs or on a
real machine.  Whether it is fast enough for real use is not known: the batch test runs MAME without throttling.**

**[HELP] Reports from real PCW8256 / PCW8512 owners wanted.**  This port has only run on MAME with our own stand-in ROMs, so these points can only be checked on a real machine: (1) the keys, in particular the Extra + key symbols (`|` `\` `^` `~` `` ` ``) and the cursor keys; (2) whether Amstrad's boot ROM starts the disk (on MAME our stand-in ROM copies the boot program in place of the printer controller's hand-over); (3) the uPD765 timing on a real drive, and whether it is fast enough to use.  If you try it, please open an issue with what works and what does not.

- `make ARCH=z80-pcw` (or `make ARCH=z80-pcw DEVICE=pcw8256`) builds `disks/pcw.dsk`, a "MV - CPC" DSK: 40 tracks,
  one side, 9 x 512B sectors, ids 0x41-0x49 (the layout of arch/z80-amstradcpc).
- ROMs: `tools/mkroms.py ~/mame/roms/pcw8256` makes them, all ours.  MAME warns about wrong checksums; that is expected.
  - `40026.ic701` (printer controller, 8041): an idle loop, and at 0x300 our Z80 boot program `tools/stage1.s`.  The
    PCW has no boot ROM; MAME copies 0x300-0x3FF of this ROM to RAM 0x0002 at reset in place of the 8041's hand-over.
  - `40027.ic801` (keyboard controller, 8048): a small scanner, assembled by mkroms.py itself.  It sends each of the
    11 key lines, inverted (1 = pressed), as MAME's gate array model reads them; they appear at 0x3FF0 of bank 3.
- Boot: stage 1 sets the uPD765 to non-DMA mode, reads the boot sector to 0x9000 (again until it reads cleanly) and
  jumps there.  `boot.s` loads the font to bank 5, hi.s to 0xF000 (bank 7) and the kernel to 0x0100.
- Files: `crt0.s` (the 300Hz interrupt; port F4 tells a new pulse; every second one scans the keys, every sixth one ticks), `hi.s` (screen, keyboard
  copy, uPD765 driver, key tables, text shadow), `console.c` (cursor, ESC parsing, key decoding), `diskio.c` (FatFs
  side, as the CPC port), `mkdisk.py`, `keys.inc` (from MAME's key definitions).  `font.inc` is the font of
  arch/z80-zxspectrum.
- Memory: kernel 0x0100-0x7FFF, process blocks 0x8000-0xEFFF (banks 0, 1, 2, 7).  0xF000 and up is hi.s.  The screen is
  banks 4 and 5 (mapped at 0x4000-0xBFFF only inside hi.s), the roller RAM (line address table) is bank 6.  Scrolling
  moves the roller RAM start (port F6).  Banks 8-15 are not used yet.
- Keys: Shift, Alt (as Control; Alt + C = Break), Caps Lock, DEL< = backspace.  The PCW has no `|` `\` `^` `~` `` ` ``
  keys: Extra + `/` `#` `6` `-` `[` give them (our choice, provisional).  The cursor keys send ESC [ A-D (checked on MAME).
- `make ARCH=z80-pcw run` opens MAME in a window at the lowest priority (`tools/run.sh`). `tools/run.sh` starts MAME with `-natural` (each host key arrives as its character, so a press shorter than a frame, as through VNC, is not lost) and `-sound none -video soft`; `MAME_OPTS=""` gives MAME's defaults.
- Typing: the keys are read at 150Hz, edge detected, into a 128-character key queue at 0xF290 (hi.s's code ends below it). Checked by hand on MAME (TK, 2026-12-20: the shell and vi without lost keys). The cursor keys were checked on MAME (2026-12-22: up, down, left and right in vi).  The missing symbol keys stay an open issue, not handled for now (vi does not need them; task #459).
- 90 x 32 text, no key repeat, no real-hardware test.

Checked on MAME 0.264 (its pcw.cpp source): the bank ports F0-F3, the roller RAM coding (F5, F6), video on (F7), system
control F8 (motor, uPD765 interrupt routing), the interrupt count F4, the keyboard controller's serial format, and that
the uPD765 needs SPECIFY with non-DMA before the first read.
