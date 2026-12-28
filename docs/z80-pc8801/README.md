# NEC PC-8801 (arch/z80-pc8801)

tizix on an NEC PC-8801: Z80, 64KB RAM mode, 5.25" 2D floppies, the text VRAM as an 80x20 console.
It runs on the M88 emulator under Wine and Xvfb, to the shell with the FAT disk, `vi`, pipes and the usual commands.
The regression list (`tools/pc88_tests.txt`) passes 23/23.  It has never run on a real machine.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Disks | `make ARCH=z80-pc8801` → `disks/drivea.d88`, `disks/driveb.d88` | Drive A: the IPL, then the kernel.  Drive B: the FAT12 volume.  `make_d88.py` wraps the raw images as 2D D88 files (40 cylinders x 2 sides x 16 sectors x 256B = 320KB). |
| IPL | `ipl.s` | Track 0 sector 1 (256B).  The ROM loads it to 0xC000.  It prints `TIZIX IPL`, has the sub CPU read 127 sectors of kernel to 0x0100, switches to 64KB RAM mode (`OUT 0x31`, 0x1A) and jumps to 0x0100. |
| Kernel start | `crt0.s` | The `z80-z80pack` start-up: the jump at 0x0100, the stack at 0x9000, the low vectors written at run time.  Block 7 (0xF000 and up) is left alone (`MEMCHK_TOP_H = 0xF0`). |
| Console | `console.c` | Writes characters into text VRAM at 0xF3C8 (120B a row: 80 characters, 40 attribute bytes).  Minimal ANSI: `ESC [ 2 J`, `ESC [ H`, `ESC [ K`, `ESC [ row ; col H`.  The blinking cursor follows through the uPD3301 CRTC. |
| Keyboard | `console.c` | The key matrix at ports 0x00-0x0A, scanned from the VRTC interrupt, edge detected, into a 32-character queue. |
| Disk | `diskio.c` | Commands to the sub CPU (the FDD side Z80) through the 8255 at ports 0xFC-0xFF.  A FatFs sector (512B) is two 256B sectors, always on one track, so one command.  FAT is on drive B (sub CPU drive 1). |
| FAT volume | `mkfatdisk.sh` | 500 sectors of 512B, one sector a cluster, padded to 327680 bytes, then made into D88.  Raw copies (`.dsk`) are kept for cpmsim. |
| Timer | `crt0.s` | VRTC at 60Hz (`TICK_HZ=60`).  The ISR writes 0xFF to port 0xE4 to acknowledge it, scans the keys, then enters the shared scheduler. |
| Test harness | `tools/winerun.py`, `tools/pc88_tests.txt` | Starts M88 under Wine on Xvfb, inserts the disks, types commands, and reads the screen from M88's process memory. |

Memory map:

| Address | Use |
| --- | --- |
| 0x0100-0x7FFF | Kernel (254 x 128B loaded; code from 0x0120) |
| 0x8000-0xEFFF | Kernel RAM (block 0), DRIVER (block 1), process blocks |
| 0xC000 | Where the ROM loads the IPL (overwritten later) |
| 0xF000-0xFFFF | Block 7: text VRAM (from 0xF3C8) and firmware variables; not process memory |

## Implementation notes

- **The kernel is loaded straight into RAM under the ROM.**  Writes reach the RAM below while the ROM is mapped at
  0x0000-0x7FFF, so the IPL reads the kernel to 0x0100 in ROM mode, then switches to 64KB RAM.
- **The disk goes through the sub CPU.**  Read = command 2 with count, drive, track, sector, then command 3 to fetch
  256B per sector.  Write = command 1 with the same, then the data.  The track number is cylinder x 2 + side.
  The handshake was read from M88's pseudo BIOS sources (`bios.asm`, `disk.asm`), not from the real ROM.
- **Keys from the VRTC interrupt.**  Scanning in the 60Hz interrupt catches keys typed while a command runs.  Port 0x00
  is part of the matrix, so it cannot serve as a console status port; the DRIVER asks the kernel (`con_rx_ready`).
- **Watch the key table.**  The `kn[]` string holds `\\`.  When one backslash was lost, every later key moved by one
  (pressing 6 gave 7).
- **Room in the kernel.**  The kernel must end below 0x8000; `f_truncate` and unused helpers were dropped to make room.
  The real kernel pipe is linked again (it was a stub for a while).
- **Room for vi.**  `vi` needs three contiguous 4KB blocks.  Shell history is built out on this port (`-DNO_HISTORY`),
  so `sh.bin` fits in two blocks.  `vi` shows 19 rows (`-DTROWS=19`).
- **It still uses the z80pack branches.**  `PLAT_DEF` includes `-DARCH_Z80PACK` for the raw block device and the timer
  code in `src/`.  `boot.s` is the cpmsim boot sector, and the raw `.dsk` copies are for cpmsim.
- **80x20, not 25 rows.**  The pseudo BIOS shows 80x20; its last row was the function key bar, which is cleared.

## Running it

- Needs `wine` and `xvfb`, plus `M88.exe` and the ROM images `N88.ROM`, `DISK.ROM`, `FONT.ROM` in `~/work/pc88`.
  None of them is in this repository.
- Build: `make ARCH=z80-pc8801` (SDCC 4.5.0).  `winerun.py boot` copies the two D88 files to `~/work/pc88`.
- In `arch/z80-pc8801/tools`:
  - `python3 -u winerun.py boot` starts M88 on Xvfb `:99` and waits for the FAT disk (about a minute).
  - `python3 -u winerun.py tests pc88_tests.txt` prints `RESULT: n / m PASS`; the exit code is 1 on any FAIL.
  - `python3 -u winerun.py run "date" "ls /"` types commands into the running M88 and prints the screen.
  - `python3 -u winerun.py shot` saves the screen to `build/pc88_shots/shot.png`.
- Test file lines are `command<TAB>expected`: empty = no output, `!text` = must not appear, otherwise must appear.
  `@vitest` runs a scripted `vi` session.
- Disks are inserted from M88's Disk menu (Alt+D), then F12 resets.  Disks given on the command line do not boot after
  the reset.  Only the file name is typed (a `\` is lost).
- `WINERUN_DISPLAY=:0` runs on the real screen, and takes over the keyboard and mouse.
- `winerun.py boot` kills any running M88 (`pkill -f M88.exe`, `wineserver -k`).  Do not run it while M88 is in use.
  Do not run `pkill -f` with a pattern that is also in your own shell's command line; it kills that shell too.
- Ubuntu's Yama (`ptrace_scope=1`) lets only a parent read `/proc/<pid>/mem`; the harness falls back to `sudo -n dd`.
- Do not put an `M88.ini` next to `M88.exe`: M88 then crashes with a page fault.
- Keys: STOP = Ctrl+C, DEL = backspace, ESC, TAB, CTRL + letter, SHIFT for the symbols.

## Open issues

Provisional (check on a real machine):
- The sub CPU handshake and the IPL, taken from the pseudo BIOS.
- The key matrix layout, also taken from the pseudo BIOS.

Known:
- The first command after boot (the first `date` of the tests) is lost now and then.
- `getticks` rounds 100 / `TICK_HZ`, so `sleep` runs a little long.
- Errors reported by the sub CPU are not checked.
- The kernel has little room left below 0x8000; new features have to be commands.
- Escape sequences other than the four above have not been tested.
- `M88.ini` crashes M88, so the faster CPU clock setting (`CPUClock=1000`) cannot be used yet.
- The table in the top README still says pipes are stubbed out; they work since the kernel pipe was linked again.

Not done: kana, GRPH, the function keys and the numeric keypad (except `/`), shell history, more regression tests
(redirection, background jobs, `sleep`), a real machine.
