# TRS-80 Model 4P (arch/z80-trs80/model4p)

tizix on a TRS-80 Model 4P (1983): Z80 4MHz, 64KB RAM, floppy drives, an 80x24 memory-mapped text screen and keyboard.
It runs on xtrs 4.9d, with the free Model 4P boot ROM built into xtrs, to the shell: FAT12 read/write, pipes, the screen,
the keyboard and a serial second console.  `python3 python/test_z80_trs80.py` passes its 6 checks.
It has never run on a real machine.

`arch/z80-trs80/` is a family: `DEVICE` picks the machine, and `model4p` (the default) is the only one so far.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Disk | `make ARCH=z80-trs80` → `disks/disk4p-0` | A JV3 image of 256B double density sectors, 18 a track.  Sector 0 unused, sector 1 the boot sector, sector 2 on one 720KB FAT12 volume (`disks/fat.img`) with the kernel in its reserved sectors.  Built by `mkdisk.py`. |
| Boot | `boot.s` | The boot ROM reads track 0, id 1 to 0x4300.  Stage A sets memory map 2, masks NMIs and moves stage B to 0xF000.  Stage B reads 127 sectors from disk sector 6 to 0x0100 with the WD1793 polled (interrupts off) and jumps there. |
| Kernel start | `crt0.s` | Map 2 and 80x24, no NMI sources, the UART at 19200 baud, the fixed vectors copied to 0x0038-0x006C, then the shared Z80 start-up.  Block 7 is left alone. |
| Console | `console.c` | The screen at 0xF800, one byte a cell, ASCII 0x20-0x7F.  Scrolling is a block move in assembly.  `ESC [ H / J / K`, CR, LF and BS are understood. |
| Keyboard | `console.c` | Memory mapped at 0xF400 + (1 << row), 8 rows of 8 keys, pressed = 1.  Scanned from the timer interrupt, edge detected. |
| Serial console | `console.c` | The UART (ports 0xE8-0xEB, 19200 8N1).  Everything printed goes there too; bytes received are read as keys, with no CR/LF translation.  The test drives the shell this way. |
| Disk I/O | `diskio.c` | WD1793 at ports 0xF0-0xF4, polled, interrupts off for each 256B sector.  A FatFs sector s is disk sectors 2+2s and 3+2s.  Three tries, with a restore between them.  Drive 0 only; `/dev/fda` and `/dev/fdb` both reach it. |
| Timer | `crt0.s` | The 30Hz timer (port 0xE0 bit 2, IM 1); reading port 0xEC acknowledges it.  `TICK_HZ=30`. |
| Tools | `tools/run.sh`, `tools/run.py` | Start xtrs on an Xvfb display with the serial port on a pty, bridged to this terminal. |

Memory map (map 2):

| Address | Use |
| --- | --- |
| 0x0038-0x006C | Fixed vectors (the same as the other Z80 ports) |
| 0x0100-0x7FFF | Kernel (254 x 128B = 127 sectors of 256B) |
| 0x4300 | Where the boot ROM puts the boot sector (inside the kernel area, so stage B moves out first) |
| 0x8000-0xEFFF | Kernel RAM (block 0), DRIVER (block 1), process blocks |
| 0xF000-0xF3FF | Block 7: not used by the kernel; boot stage B ran here |
| 0xF400 | Keyboard |
| 0xF800 | Screen |

About 28KB of the 64KB go to processes.

## Implementation notes

- **The boot sector moves out of the way.**  The boot ROM loads it at 0x4300, inside the kernel's 0x0100-0x7FFF.
  Stage A only copies stage B (at most 224 bytes) to 0xF000, which the kernel never uses.
- **The same layout as the MSX port.**  Map 2 gives RAM up to 0xF3FF, so the kernel from 0x0100 and the process
  blocks from 0x8000 fit as on MSX.  The `ARCH_Z80_TRS80` branches in `src/` make the trims the 0x8000 limit needs.
- **The disk is one FAT12 volume with a boot header.**  Two 256B disk sectors make a 512B FatFs sector.  The kernel
  starts at FatFs sector 2 (disk sector 6).  `mkfs.fat` writes the BPB and `mkdisk.py` keeps it.
- **`fat.img` is kept between builds.**  `disk4p-0` is rebuilt from it when the kernel or boot changes.
  `run.sh` and the test boot a copy in a temporary directory, so files written in xtrs are gone when it exits.
- **The UART as a second console.**  The UART holds one byte, and only the main code reads it; the ISR writes only
  the key queue.  So the two sources need no locking.  With no UART (xtrs reads 0xFF) output to it is skipped.
- **Keys the TRS-80 lacks.**  `| \ [ ] { } ~ ` _ ^` are Clear + `Q W E R T Y U I O P`.

## Running it

- Build: `make ARCH=z80-trs80` (SDCC 4.5.0; `DEVICE=model4p` is the default).
- xtrs 4.9d: the scripts look for `~/tizix/work/xtrs/src/xtrs-4.9d/xtrs`; set `XTRS=` to use another binary.
  No commercial ROM is needed.
- Run: `make ARCH=z80-trs80 run` (or `sh tools/run.sh disks/disk4p-0`).  xtrs starts on Xvfb `:97` and the shell is on
  this terminal through the serial port.  Ctrl+] quits.  `TZ_XDISPLAY=:0` shows the xtrs window on a real display.
- Test: `python3 python/test_z80_trs80.py` builds, boots and runs `echo abc | cat`, `ls /bin | wc`, a redirect and
  `cat` of the file, `cat /etc/rc` and `uptime` through the serial pty.
- Keys on the emulated keyboard: Break = Ctrl+C, Left = backspace, Shift + arrows = cursor keys (`ESC [ D C A B`),
  Ctrl + letter = control characters, Clear + `Q`-`P` = the missing symbols.
- Real machine: a Model 4P with a floppy drive, or a floppy emulator, for `disks/disk4p-0`.  Not tried.

## Open issues

Provisional (check on a real machine):
- The boot, the WD1793 timing and the key matrix, so far seen only on xtrs.

Known:
- `vi` is not tuned for this screen.

Not done: key repeat, a cursor, shell history (built out with `-DNO_HISTORY`), writing back to a real floppy, a real machine.
