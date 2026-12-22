# Homebrew 8088 board BIOS (arch/x86-ia16board)

A small BIOS of our own for a homebrew 8088 single-board computer: an OKI 80C88, 512KB of SRAM, an FT245RL USB
serial chip as the console, and a Compact Flash card on an 8-bit bus. It is meant to boot the `x86-ia16` image.
The Makefile also builds it for QEMU and boots that image there (`make smoke` looks for the shell prompt); no result is recorded.
The photo is named as work in progress, and the sources record no run on the board.

This folder holds only the BIOS (`bios/`) and a photo of the board in progress (`doc/board-photo-wip.png`).
The kernel and commands are those of `x86-ia16`.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Build | `bios/Makefile` | `make` → `bios.bin`, 32KB for a 28C256 EEPROM. `make qemu` → `bios.qemu_rom`, the same code for QEMU (a 16550 and a 16-bit IDE disk instead), padded to 64KB. |
| Layout | `bios/bios.ld` | `_start` at the start of the 32KB (physical 0xF8000); the reset vector at offset 0x7FF0 (physical 0xFFFF0). |
| Start | `bios/bios.s` | Stack at 0x7000:FFF0, a banner, all 256 vectors set to an "unimplemented INT" panic, then the real ones; checks the vector table reads back (low SRAM test). Sets up the 8259 with every IRQ masked. |
| Boot | `bios/bios.s` | Reads LBA 0 of drive 0x80 to 0000:7C00, checks 55AA and jumps there with DL=0x80. |
| Console | `bios/bios.s` | INT 10h AH=0Eh (and 03h, 0Fh), INT 16h AH=00h / 01h, through the FT245 (data 0x3F8, status 0x3FC; 0x3FD on QEMU). An unimplemented INT 10h function halts. |
| Disk | `bios/int13.s` | INT 13h AH=00h, 02h, 03h, 08h, 41h, 42h, 43h on the CF / IDE registers at 0x1F0. Fixed geometry: 63 sectors, 16 heads. 8-bit transfers on the board, 16-bit on QEMU. |
| Other services | `bios/bios.s` | INT 11h returns 0, INT 12h returns 512 (KB), INT 15h answers AH=88h (other functions return an error). INT 17h, 18h, 1Ah, 1Ch and 21h have their own stubs that halt with their number. |

## Implementation notes

- **Only what is needed, and loud about the rest.**  Every vector that is not implemented points at a panic that
  halts with a message. An 8086 does not pass the vector number to the handler, so a few likely ones (17h, 18h, 1Ah,
  1Ch, 21h) have their own stub to print it; the rest print FF. An unimplemented INT 10h function halts with its AH.
- **One device, fixed geometry.**  INT 13h serves one disk with a fixed 63 x 16 geometry, and also the INT 13h
  extensions (AH=41h-43h), which `x86-ia16`'s stage1 uses for drives 0x80 and up.
- **The same source for the board and QEMU.**  `--defsym QEMU=1` switches the console status port and the disk
  transfer width, so the BIOS can be tried on QEMU before the hardware is finished.

## Running it

- Toolchain: ia16-elf-as, ia16-elf-ld, ia16-elf-objcopy, and `qemu-system-i386` for the QEMU targets.
- `make run` boots `../../x86-ia16/disk/floppy_tz.img` (or `IMG=...`) as an IDE disk on QEMU with this BIOS
  (`-cpu 486 -m 4`), console on the terminal.
- `make smoke` does the same for 8 seconds and saves the output in `smoke.log`.
- For the board: write `bios.bin` to a 28C256.

## Open issues

Known:
- No run on the board is recorded; only the QEMU targets are in the Makefile's tests.
- The disk geometry is fixed for one device.
- After a failed boot the BIOS sits in a key echo loop.

Not done: a real-time clock (INT 1Ah halts), the printer (INT 17h halts), any screen other than the serial console.
