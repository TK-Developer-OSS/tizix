# Bare MC68000 with an Arduino Mega2560 (arch/m68k-mega)

tizix on a bare MC68000 at 4MHz with 1MB SRAM (two AS6C4008) and an SD card.  There is no ROM: an Arduino Mega2560
writes the kernel into the SRAM, then drives /DTACK, the clock, the UART, the SD card and the timer interrupt.
It works on the real board (shell, pipes, background jobs, XMODEM).  The simulator is `m68ksim` (rocket68 core).
The m68ksim section of `python/run_regress.sh` and the cross-target tests (`python3 python/test_args.py m68k-mega`)
cover it.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Build | `make ARCH=m68k-mega` → `build/arch/m68k-mega/obj/kernel.bin`, `rom.h`, `m68ksim`, `disk.img` | m68k-elf-gcc 8.3.0, `-mcpu=68000`.  The kernel must stay within 32KB (slot 1 starts at 0x8000). |
| "ROM" | `tools/bin2romh.py` → `rom.h` | The kernel as a C array, copied into `arduino/MEGA2560_68000_DTACK_TEST/`.  The kernel lives in the sketch, not on the SD card. |
| Bus host | `arduino/MEGA2560_68000_DTACK_TEST/` | The Mega firmware: SRAM transfer and verify, clock, reset, /DTACK, UART, SD, Timer5 → level 6. |
| Kernel start | `crt0.s`, `kmain.c` | The vector table at 0x000000, exception reporters, the level 6 tick (vector 30), TRAP #0 (kexec), TRAP #1 (yield).  `kmain` makes slot 0 runnable and calls the shared `init()`. |
| Console | `console.c` | Polls the UART MMIO (TXRDY / RXRDY).  The Mega has no UART interrupt. |
| Disk | `diskio.c` | Raw 512-byte sectors through byte-wide MMIO registers; FatFs runs on the 68000. |
| Loader | `loader.c`, `user/cmd.ld`, `user/crt0cmd.s` | Puts a position-independent command image into a 32KB slot. |
| Simulator | `m68ksim.c` | rocket68 plus the board: RAM, the UART and SD registers, the level 6 tick from the host clock. |
| Board probe | `arduino/busprobe_20260920/` | An older firmware for checking the SRAM board; kept for reference. |

Memory map (from `include/plat.h`):

| Address | Use |
| --- | --- |
| 0x000000-0x007FFF | Slot 0: vectors, kernel image and bss |
| 0x008000-0x0F7FFF | Slots 1-30, 32KB each, for commands |
| up to 0x0FFFFF | Kernel stack, down from `__stack_top` = 0x100000 |
| 0x500000-0x500005 | SD registers: LBA high / mid / low, CMD (1 read, 2 write), STATUS (ERROR, DATA_RDY), DATA |
| 0x900000 | UART DATA (even byte, UDS) |
| 0x900001 | UART STATUS (odd byte, LDS) |

A20 = 1 selects the device space.  With it, A23 = 1 is the UART and A22 = 1 is the SD card.  The Mega looks only at
A1-A4, so registers alias inside each device.

Command slot layout: the image (header in the first 32 bytes, `_start` at +0x20, image plus bss at most 24KB), then
`argv[]` and its strings, then the stack down from the slot's top.

## Implementation notes

- **The SRAM is the ROM.**  The Mega holds the 68000 in reset, writes the image into SRAM and verifies it, starts the
  4MHz clock, frees the bus and releases /HALT and /RESET.  The image is linked at 0, vectors included.
- **The Mega never drives data into SRAM at run time.**  It only answers /DTACK.  So the SD card cannot use DMA: the
  68000 moves every byte through `SD_DATA`, as with the UART.  The same `diskio.c` works on the board and in m68ksim.
- **The Mega does not know FAT.**  It reads and writes raw sectors.  FatFs runs in the kernel, as on z80pack and
  z80-tkboard.
- **A22 inverted is the SD card's CS.**  The card is selected only while the 68000 touches its space.  The CPU waits on
  /DTACK holding the address, so the Mega completes one whole transaction inside one bus cycle.  A22 needs a pull-down.
- **Commands are position independent.**  They are compiled with `-mpcrel` and linked once at 0.  The loader does not
  patch the image.  Earlier, each command was relinked for every slot (21 commands x 31 slots = 651 files).
- **The tick rate is chosen on the real board.**  `TICK_HZ` is 25: 100, 50, 25, 12 and 6Hz were measured, and 25 gave
  the fastest response.  It must match Timer5 in the firmware (`OCR5A = 9999`) and divide 100.
- **Waits give the CPU away.**  `KYIELD()` is `trap #1`: the same save / pick / restore as the tick, without counting
  a tick.  Without it, starting an external command took about 1.5 s at the old 1Hz tick.
- **Exceptions are reported.**  rocket68 does not raise an address error for odd word accesses, so alignment bugs show
  only on the board.  `crt0.s` prints `*** EXC nn PC=xxxxxxxx HALT ***` straight to the UART and stops.
- **The idle loop is a NOP spin.**  `stop #0x2000` made m68ksim keep control for seconds, so Ctrl+] did not work after
  shutdown.
- **Firmware speed.**  The Mega's bus loop is hand-tuned: its own `for(;;)` instead of `loop()`, an unrolled /AS
  watch in assembler (125ns per sample), and a true /DTACK handshake with interrupts off.  `ls /bin` went from
  10.65 s to 4.2 s, about 318k bus cycles per second.

## Running it

- `make ARCH=m68k-mega run` boots in m68ksim with the console on the terminal.  Ctrl+] quits; Ctrl+C goes to tizix.
- In the Docker image, `tizix m68k` boots the same.
- rocket68 (MIT, github.com/habedi/rocket68) is not in the repo.  Put it in `arch/m68k-mega/rocket68/`; the Makefile
  builds its static library.
- After a change of `TICK_HZ`, run `make clean`.  Commands whose content depends on it (a, b, rx, sh, sleep, uptime,
  vi) must be rebuilt on the SD card too.
- The real board: build the firmware and write it with `build_and_flash.ps1` (Windows, avr-gcc, avrdude).
  `tizix.ps1` is a serial client at 115200 bps.  Opening the port resets the Mega, so the boot log starts over.
- `dd` `build/arch/m68k-mega/obj/disk.img` (32MB FAT16) to the SD card.
- The `.ps1` scripts and the firmware's serial output must be ASCII only: PowerShell 5.1 reads BOM-less UTF-8 as cp932.
- Only one program can hold the serial port.  Close the terminal before flashing or running `tizix.ps1`.
- A good boot shows `verify OK=... NG=0` and `UDS NG=0  LDS NG=0` before `---- release CPU ----`.

## Open issues

Known problems:
- The 24-bit LBA limits the card to 8GB.  Larger cards are misread.
- Every SRAM access waits for the Mega to answer /DTACK, so the 68000 runs far below 4MHz.
- The README in the sketch folder still describes an older setup (1Mbps serial, a 1-second timer, I/O at 0x1F0000).
  `include/plat.h` and the firmware source are the current reference.

Not done:
- A small circuit (74HC74 + 74HC08) to answer /DTACK for SRAM by itself; it is the planned next speed-up.
- The ESP32 space at 0x300000 (A21) is reserved but not implemented.
