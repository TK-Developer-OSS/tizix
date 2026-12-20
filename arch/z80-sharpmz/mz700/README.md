# arch/z80-sharpmz/mz700 - Sharp MZ-700

tizix on a Sharp MZ-700 (Z80 3.5MHz, 64KB RAM, 40x25 text, cassette tape).  The file system is read only, from the tape.

**Status: runs on MAME (`mz700`) to the shell; `python3 python/test_z80_sharpmz.py` passes 8/8** (with our own stand-in
ROMs, below).  Never run on a real machine.  It is not known whether the speed is practical: the test runs MAME
unthrottled, and every command costs about one pass of the tape (2 minutes of tape time).

**[HELP] Reports from real MZ-700 owners wanted.**  This port has only run on MAME with our own stand-in ROMs, so these points can only be checked on a real machine: (1) the keys, in particular lower case, the symbols, the cursor keys and F1 as ESC; (2) the display codes of the symbols and lower case letters (our stand-in font uses the same table, so MAME cannot catch a wrong one), and ALPHA as a case lock; (3) the tape: the motor control (PC3 pulse length), the timing margins on a real deck, and that the MZF data is recorded once (not twice).  If you try it, please open an issue with what works and what does not.

- `make ARCH=z80-sharpmz` builds `disks/tizix.wav`, the tape: the kernel as a standard MZF file (`disks/tizix.mzf`,
  loaded by the monitor), then the FAT volume (`disks/fat.img`) in our own fast block format.  `disks/tizix.tfs` is the
  time where the volume part starts.  `tools/run.sh` runs it in a MAME window.
- Boot: the monitor loads `tizix.mzf` to 0x1200 (on a real machine: `L` and PLAY); `boot.s` clears the screen, sets up
  the 8255 / 8253, maps 0x0000-0x0FFF to RAM, moves a copier to 0xCF00, and that copies the kernel to 0x0100.
- Memory: all RAM (OUT E0 / E1).  VRAM and the I/O at 0xE000 are mapped in (OUT E3) only inside short `__naked` routines,
  with interrupts off; then 0xD000-0xFFFF are not RAM, so those routines do not use a process stack.
  Kernel 0x0100-0x64FF (200 x 128B loaded), blocks from 0x8000.  Block 7 (0xF000-0xFFFF) is not process memory: the
  tape flags at 0xF3F0, the screen shadow (ASCII, for the tests) at 0xF400, the FAT copy at 0xF800, the last three
  sectors read at 0xFA00.
- Timer: 8253 channel 1 = 15.7kHz / 262 (about 60Hz) clocks channel 2, a one-shot (mode 0, count 1) that the ISR rearms.
  `TICK_HZ=60`.
- Typing: the keys are read from the ISR, edge detected, into a 128-character key queue at 0x7F00 (between the kernel and the process blocks). `tools/run.sh` starts MAME with `-natural` (each host key arrives as its character, so a press shorter than a frame, as through VNC, is not lost) and `-sound none -video soft`; `MAME_OPTS=""` gives MAME's defaults. A harder batch check (double letters, typing in vi through MAME's natural keyboard) passes; not yet checked by hand (task #473). The MZ-700 has no ESC key: F1 gives ESC (task #472).
- Screen: display codes (`asc2dc[]` in `console.c`).  Keys: the matrix as MAME has it; letters in upper case, lower case
  with SHIFT, as the machine itself; ALPHA swaps the two.  BREAK = Ctrl+C.
- Tape (`diskio.c`, `tools/mktape.py`): a block = a 600-bit lead-in, 0xA5, the sector number, 512 bytes, a sum; a bit is
  one half wave (91 / 181 us), a byte ends with a long stop half wave (the time to store it).  Only the sectors in use
  are on the tape, the directories first, then an end block.  A read hunts forward for its sector; past the end it shows
  REWIND at the top right: rewind to the start of the volume part and press PLAY.  FatFs is read only
  (`FF_FS_READONLY=1`, `fsro.c`: writes fail with "write protected").  The FAT sector and the last three sectors are kept
  in RAM.  While a read goes on, the timer interrupt does not switch tasks (the gap between two blocks is only 54 ms).
- MAME does not emulate the tape motor (PC3 pulses, PC4) or the user: the kernel also keeps the motor state and a rewind
  request in RAM, and `python/test_z80_sharpmz.lua` / `tools/tape.lua` act on them.

ROMs: `tools/mkroms.py` makes our own `1z-013a.rom` (`tools/monitor.s`: reads the first MZF on the tape and starts it,
no command prompt) and `mz700fon.int` (our 8x8 font at the display codes of `asc2dc[]`) into `~/mame/roms/mz700`.
No Sharp code or data.

Provisional (check first on a real machine or with the manual):
- The display codes of the symbols and lower case letters (`asc2dc[]`): our stand-in font is built from the same table,
  so MAME cannot catch a wrong one.
- ALPHA as a case lock (on the real machine it leaves the GRAPH mode); no GRAPH characters.
- The motor control (PC3 pulse length) and the timing margins of the tape reader on a real deck.
- The MZF is recorded with the data once (not twice); the real monitor only reads the copy after a checksum error.
- The clock runs slow while the tape moves: the interrupts are off while a block is read (`uptime` shows about 44 s
  after the test's minutes of tape).

Not done: writing (a tape is read only here), the floppy (MZ-1E05, task #437), the cursor, key repeat, MZ-80K (its ROM at
0x0000 cannot be switched out), MZ-2500.
