# arch/z80-pc6001/mk2 - NEC PC-6001mkII / PC-6601

tizix on a PC-6001mkII (or PC-6601) with 64KB RAM and the cassette tape.  The file system is read only, from the tape.

**Status: runs on MAME (`pc6001mk2`) to the shell; see `python3 python/test_z80_pc6001.py`** (with our own stand-in
ROMs, below).  Never run on a real machine.  It is not known whether the speed is practical: the tape gives 100 bytes
a second, so the kernel takes about 4 minutes to load and every command costs about one pass of the tape (11 minutes
of tape time); the test runs MAME unthrottled.

**[HELP] Real PC-6001mkII / PC-6601 owners wanted.**  This port has only run on MAME with our own stand-in ROM.  On a
real machine it needs a loader read with CLOAD from BASIC (not written yet).  If you have a working machine and a way
to play a tape image into it, please open an issue: a test run, or the boot sequence of the real ROM, would let us
write the loader.

**[HELP] Reports from real PC-6001mkII / PC-6601 owners wanted.**  This port has only run on MAME with our own stand-in ROMs, so these points can only be checked on a real machine: (1) the keys, in particular lower case with SHIFT / CAPS and the function-key aliases for the missing symbols; (2) the tape speed of a real sub CPU (MAME: 100 bytes a second), how a real deck is started and stopped, and whether port 0x90 needs an acknowledge; (3) (a loader read with CLOAD is still needed first: see the paragraph above).  If you try it, please open an issue with what works and what does not.

- `make ARCH=z80-pc6001` builds `disks/tizix.p6`, the tape as the bytes the sub CPU hands over (MAME's `cart2`, the
  `.p6` form): the kernel in 512-byte blocks, then the FAT volume (`disks/fat.img`), then an end block
  (`tools/mktape.py`).  `tools/run.sh` runs it in a MAME window.
- Boot: our stand-in ROM (`tools/p6rom.s`) reads the kernel blocks to 0x0100, maps RAM over itself and jumps there.
  On a real machine a loader (a BASIC or machine-code program read with CLOAD) would have to do that: not written.
- Memory: all RAM (0xF0 / 0xF1 = 0xDD, 0xF2 = 0xFF).  The N60 text screen (32x16) is RAM at 0xE000 (port 0xC1 = 0x02,
  0xB0 bits 1-2 = 01), so block 6 (0xE000-0xEFFF) is reserved; blocks 2-5 and 7 are process memory (a pipe needs
  three of them besides the shell).  Above the kernel (it ends below 0x6000): 0x7000 the FAT copy, 0x7200-0x77FF the
  last three sectors read, 0x7E00 the IM 2 table (I = 0x7E), 0x7F00 the tape byte ring.
- Interrupts (IM 2, `crt0.s`; `src/kernel.c` leaves IM 2 on for this port): 0x02 / 0x14 a key / a function key (code at
  port 0x90), 0x06 the timer (1950Hz / (port 0xF6 + 1) = 97.5Hz, `TICK_HZ=100`), 0x08 a byte from the tape (port 0x90),
  0x12 the end of the tape.
- Typing: each key from the sub CPU goes into a 128-character key queue at 0x7800. `tools/run.sh` does not use `-natural`: MAME's PC-6001 natural keyboard has no lower case and no Enter. The sub CPU reads the keys about 250 times a second, so one-frame presses and double letters arrive (batch check); not yet checked by hand (task #473).
- Keys: as MAME's sub CPU gives them: letters in upper case, lower case with SHIFT or CAPS.  MAME's keyboard has no
  `| > < { } \ ~ ` _`: F1-F5 give `| > < { }`, SHIFT F1-F5 `\ ~ ` _` and Ctrl+C (`console.c`, provisional).
- Tape (`diskio.c`): a block = 'T' 'Z' 0xA5, the sector, 512 bytes, a sum.  Only the sectors in use are on the tape, the
  directories first.  A read plays the tape (port 0xB0 bit 3), takes the bytes by interrupt, and hunts forward for its
  sector; at the end of the tape it shows REWIND at the top right and plays again (MAME rewinds the tape by itself at
  its end).  FatFs is read only (`FF_FS_READONLY=1`, `fsro.c`: writes fail with "write protected").  While a read goes
  on, the timer only counts (no task switch); MAME stops the timer while the tape plays anyway, so the clock stands
  still then.
- The volume holds only the commands in `mkfatdisk.sh` KEEP (sh, ls, cat, echo, wc, grep, head, tail, uptime, uname,
  free, df, date, rsyslog): each one on the tape costs reading time.  `/etc/rc` has no `hwclock` (no clock chip).

ROMs: `tools/mkroms.py` makes our own `basicrom.62` (`tools/p6rom.s`), `cgrom60.62` / `cgrom60m.62` (our 8x8 font in
16-byte cells, ASCII) and empty `voicerom.62` / `kanjirom.62` into `~/mame/roms/pc6001mk2`.  No NEC code or data.

Provisional (check first on a real machine or with the manual):
- The loader for a real machine (see Boot), the tape speed of a real sub CPU (MAME: 100 bytes a second), how a real deck
  is started and stopped (only MAME's PLAY / STOP latch is used), whether port 0x90 needs an acknowledge.
- The function key aliases for the missing symbols.

Not done: writing (a tape is read only here), the floppy (PC-6031: `boot.s` and `mkdisk.py` are the unrun draft of a
floppy boot, kept for that), cursor, key repeat, the N66 (40x20) screen.  The original PC-6001 (16KB, no RAM over the
ROM) is not a target.
