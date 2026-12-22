# Sharp MZ-700 (arch/z80-sharpmz/mz700)

tizix on a Sharp MZ-700: Z80 3.5MHz, 64KB RAM, 40x25 text, cassette tape.  The file system is read only, from the tape.
It runs on MAME (`mz700`) to the shell, with our own stand-in ROMs, and `python3 python/test_z80_sharpmz.py` passes 8/8.
It has never run on a real machine.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Tape | `make ARCH=z80-sharpmz` → `disks/tizix.wav` | The kernel as a standard MZF file (`disks/tizix.mzf`), then the FAT volume (`disks/fat.img`) in our own fast block format (`tools/mktape.py`). `disks/tizix.tfs` is the time where the volume part starts. |
| Boot | `boot.s` | The monitor loads `tizix.mzf` to 0x1200 and runs it.  `boot.s` clears the screen, sets up the 8255 / 8253, maps 0x0000-0x0FFF to RAM, moves a copier to 0xCF00, and that copies the kernel to 0x0100. |
| Kernel start | `crt0.s` | Maps all 64KB to RAM (OUT E0 / E1), the stack, IM 1, the screen shadow; the rest is shared with the other Z80 ports (`arch/common-z80`). |
| Console | `console.c` | The screen in display codes (`asc2dc[]`), the key matrix scan in the ISR, a 128-character key queue. |
| Disk | `diskio.c`, `fsro.c` | Sectors from the tape; FatFs built read only (`FF_FS_READONLY=1`). |
| Timer | `crt0.s` | 8253 channel 1 = 15.7kHz / 262 (about 60Hz) clocks channel 2, a one-shot (mode 0, count 1) that the ISR rearms.  `TICK_HZ=60`. |
| Stand-in ROMs | `tools/mkroms.py`, `tools/monitor.s` | Our own `1z-013a.rom` (reads the first MZF on the tape and starts it, no command prompt) and `mz700fon.int` (our 8x8 font at the display codes of `asc2dc[]`), into `~/mame/roms/mz700`.  No Sharp code or data. |

Memory map:

| Address | Use |
| --- | --- |
| 0x0100-0x64FF | Kernel (200 x 128B loaded) |
| 0x7F00-0x7F7F | Key queue (between the kernel and the process blocks, always RAM) |
| 0x8000-0xEFFF | Process blocks |
| 0xF3F0, 0xF3F1 | Tape flags: the motor state wanted, a rewind request |
| 0xF400 | Screen shadow (ASCII, read by the tests) |
| 0xF800 | Copy of the FAT sector |
| 0xFA00-0xFFFF | The last three sectors read |

Block 7 (0xF000-0xFFFF) is not process memory.

## Implementation notes

- **VRAM and I/O are mapped in only for a moment.**  All 64KB is RAM.  VRAM and the I/O at 0xE000 are mapped in
  (OUT E3) only inside short `__naked` routines, with interrupts off.  While they are mapped, 0xD000-0xFFFF are not
  RAM, so those routines do not use a process stack.
- **Our own fast tape format.**  A bit is one half wave (0 = 91 us, 1 = 181 us); a byte ends with a long stop half
  wave, which gives the time to store it.  A block = 600 zeros of lead-in, 0xA5, the sector number, 512 bytes, a sum.
  A run of more than 16 zeros occurs only in the lead-in, so the hunt cannot be fooled by the data.
- **Only the sectors in use are on the tape**, the directories first, then an end block.  A read hunts forward for its
  sector; past the end it shows REWIND at the top right of the screen.
- **Caching against tape passes.**  FatFs reads a directory sector, the FAT, then the same directory sector again; the
  FAT sector and the last three sectors read are kept in RAM, so those reads do not cost a pass of the tape.
- **No task switch during a read.**  The gap between two blocks is only 54 ms of lead-in; a task switch away would
  miss the next block every time.  While a read goes on (`tape_busy`) the timer only counts.
- **The motor and the user, for MAME.**  MAME does not emulate the motor flip-flop (PC3 pulses, read back on PC4).  The
  kernel also keeps the motor state and a rewind request in RAM (0xF3F0, 0xF3F1);
  `python/test_z80_sharpmz.lua` and `tools/tape.lua` act on them.
- **Keys.**  The ISR scans the matrix (the layout as MAME has it), edge detected, into the 128-character queue.
  Letters come in upper case, lower case with SHIFT, as on the machine itself; ALPHA swaps the two.  BREAK =
  Ctrl+C, DEL = backspace, the arrows = ESC [ A-D.  The MZ-700 has no ESC key: F1 gives ESC.

## Running it

- `tools/run.sh` opens MAME in a window, at the lowest priority (`nice -n 19`), with `-natural`
  (each host key arrives as its character) and `-sound none -video soft`.  `MAME_OPTS=""` gives MAME's defaults.
- **Fast mode (the default of `run.sh`, for trying it by hand).**  No tape is played: `tools/tape.lua` writes the kernel
  to its load address and starts it, and catches each call of `tape_blk()` to copy the sector from `disks/fat.img`
  straight into memory.  The shell comes up at once and commands start without waiting.  The kernel is not changed.
- **The real tape:** `MZ_TAPE=1 tools/run.sh`.  Loading the kernel takes about 3 minutes of tape time, and each command
  costs about one pass of the tape (2 minutes).
- `tools/tape.lua` also turns on MAME's speed display and turns off the throttle, as MAME's own UI keys (F10, F11) do
  not work while the machine has a keyboard.
- Keys in MAME: F1 = ESC; the host's Delete, Backspace and Page Down = DEL; F6 = ALPHA.  MAME's natural keyboard
  maps nothing to the host's Backspace, so `tape.lua` presses DEL for it.
- The batch test (`python3 python/test_z80_sharpmz.py`) always goes through the real tape path.
- Drawing the window is slow on a weak GPU: on our PC (Intel HD Graphics 2500, viewed through x11vnc) MAME reaches
  only 1.5-2x the real speed with a 1280x800 window, against 22x with no window.

## Open issues

Provisional (check first on a real machine or with the manual):
- The display codes of the symbols and lower case letters (`asc2dc[]`): our stand-in font is built from the same table,
  so MAME cannot catch a wrong one.
- ALPHA as a case lock (on the real machine it leaves the GRAPH mode); no GRAPH characters.
- The motor control (PC3 pulse length) and the timing margins of the tape reader on a real deck.
- The MZF is recorded with the data once (not twice); the real monitor only reads the copy after a checksum error.
- The keys: lower case, the symbols, the cursor keys and F1 as ESC.

Known:
- The clock runs slow while the tape moves: interrupts are off while a block is read (about 0.7 s), so ticks are lost
  (`uptime` shows about 44 s after the test's minutes of tape).
- It is not known whether the speed is practical: every command costs about one pass of the tape.
- Not checked by hand yet: typing in the window after the key queue change (task #473), Backspace / Page Down as DEL.

Not done: writing (a tape is read only here), the floppy (MZ-1E05, task #437), the cursor, key repeat, MZ-80K (its ROM
at 0x0000 cannot be switched out), MZ-2500.
