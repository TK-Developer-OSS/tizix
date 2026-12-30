# Homebrew Z80 board (arch/z80-tkboard)

tizix on a wire-wrapped Z80 board: a Toshiba Z80 at 8MHz, 32KB ROM at 0x0000, 32KB SRAM at 0x8000, an FT245RL USB serial
module as the console, and an SD card on a bit-banged SPI port.  An ESP-WROOM-02 on the same latch gives WiFi.
It works on the real board.  The regression tests also run on `z80boardsim`, our simulator of the board on z80pack's Z80 core.
This is the board tizix was first written for (see "Why tizix exists" in the top README).

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| ROM image | `make ARCH=z80-tkboard` → `boot.rom` | The kernel, run in place from ROM (0x0000-0x7FFF).  There is no boot loader: `crt0.s` holds the reset vector. |
| SD card image | `mkfatdisk.sh` → `sdcard.img` | A raw FAT12 image of 8192 sectors (4MB), no partition table, written to the whole card. |
| Kernel start | `crt0.s` | Sets the SPI / ESP latch (port 0x80) to its idle value 0xDF, wakes the FT245 (blank lines, a countdown, a status line), clears the receive ring, `IM 1`, then the shared start-up in `arch/common-z80`. |
| Vectors | `crt0.s` | Burnt into ROM with `.org`: reset at 0x0000, the ISR at 0x0038, the same fixed entry points as `z80-z80pack` at 0x003B-0x006C, and a yield entry at 0x006D. |
| Console | `console.c` | Output: a plain `OUT` to port 0x01.  Input: only from the 256-byte ring at 0x9F00 that the ISR fills. |
| Disk | `diskio.c`, `sdcard.s`, `spi.s` | SD in SPI mode (CMD0/8/ACMD41/16/58/17/24) over a bit-banged SPI (74HC574 out, 74HC541 in, port 0x80).  One card; FatFs drive 0. |
| Timer | `crt0.s` | A PIC's GP5 output (Timer0, 500us high / 500us low) and the FT245 `~RXF` are diode-ORed onto `INT`.  The ISR reads port 0x10 bit 6 to tell them apart. |
| WiFi | `espuart.s`, `user/netesp.c` | A bit-banged UART at 9600 8N1 with CTS, on spare bits of the SD latch, to an ESP-WROOM-02 running ESP-AT.  It is linked into the `net` command, not the kernel. |
| Bring-up monitor | `boot.s` → `make boot` → `monitor.rom` | A stand-alone monitor to check the SPI and UART wiring.  It is not tizix. |
| Simulator | `sim/` → `z80boardsim` | Our own machine on the Z80 core of z80pack 1.37, with a timer interrupt, a virtual SD card, and the ESP's UART.  `make sims` builds it.  The real board does not need it. |

I/O ports (`include/hw.h`):

| Port | Use |
| --- | --- |
| 0x01 | FT245 data |
| 0x10 | Status latch (write first, then read): bit 6 = FT245 `~RXF`, bit 5 = `TXE#`.  Bit 0 written = ROMKILL, so always write 0. |
| 0x80 out | bit 7 MOSI, bit 6 SD CS (1 = off), bit 5 SCK, bit 4 ESP `~RST`, bit 1 ESP CTS (0 = may send), bit 0 TX to the ESP |
| 0x80 in | bit 7 MISO, bit 0 RX from the ESP |

Memory map:

| Address | Use |
| --- | --- |
| 0x0000-0x006F | Reset, ISR and fixed vectors (in ROM) |
| 0x0080-0x7FFF | Kernel code (ROM) |
| 0x8000-0x8FFF | Block 0: kernel RAM; the receive ring head / tail at 0x8D96 / 0x8D97 |
| 0x9000-0x9EFF | Block 1: the resident DRIVER (must stay under 0xF00 bytes) |
| 0x9F00-0x9FFF | FT245 receive ring (256B, page aligned) |
| 0xA000-0xFFFF | Process blocks |

## Implementation notes

- **ROM instead of a boot sector.**  The kernel runs in place from ROM, so the vectors that `z80-z80pack` writes at run
  time are placed with `.org` at link time.  The addresses are the same, so commands work on both.
- **The ROM is full.**  The kernel must end below 0x8000.  The board's kernel is about 1.1KB larger than the `z80-z80pack`
  one (the SD and SPI driver), so it overflows first; `run_regress.sh` builds the ROM on every run to watch this.
  `SDDBG=1` logs every SD read and write, and drops the built-in `ps` / `kill` to make room.
- **The ISR touches only AF and HL for a received byte.**  It saves just those two.  It once clobbered BC, which broke
  SPI transfers that were interrupted (B = bit count, C = port).
- **A 256-byte receive ring on a page boundary.**  The head is the low byte of the address, so it wraps with a plain
  `inc`.  A 64-byte ring overflowed on one XMODEM packet (133 bytes).  There is no full check, to save ROM.
- **Yield does not count a tick.**  `KYIELD` enters at 0x006D by `call`, does `di`, and shares only save / pick /
  restore with the timer ISR.  When it counted ticks, polling made time run fast: `sleep` ended at once and the cursor
  keys split into three keys.
- **The start-up copies the proven bring-up sequence.**  The FT245 shares USB power with the board, and the PC needs
  seconds to open the port.  Which part of the sequence matters is not known, so it is kept as it was.
- **SD card addressing.**  CMD58 reads CCS; a standard-capacity card gets block number x 512.  The real board was
  checked with a 2GB SDSC card.  The simulator's card acts like SDHC with no write busy time, so it cannot test this.
- **Errors go straight to the console.**  An SD error message bypasses redirection; written to a file it would call
  FatFs from inside FatFs.
- **The ESP code obeys the command rules.**  `espuart.s` is hand-written position-independent code (only `jr` / `djnz`,
  no data addresses, IY and IX untouched).  Interrupts are off for each byte, because one bit is 833 T-states at 8MHz.
  The ESP sends only while CTS = 0, and keeps the rest in its 128-byte FIFO.

## Running it

- Build: `make ARCH=z80-tkboard` (SDCC 4.5.0).  Check the `ROM image end ... (free N B)` line; after changing a header such
  as `kmem.h`, `make clean` first.
- Simulator: build it once with `git clone --branch 1.37 https://github.com/udo-munk/z80pack ../z80pack` and
  `make sims Z80PACK_DIR=../z80pack`.  Then `make ARCH=z80-tkboard run` starts `z80boardsim -x` with `kernel.ihx`.  It rebuilds `sdcard.img` only when
  `user/*.c` or the kernel is newer.  Ctrl+\ quits (also `tizix z80-tkboard` in the Docker image).
  `TZSIM_TRACE=1` writes the last instructions and I/O to `z80boardsim_trace.log` after a crash (`sim/tztrace.h`).
- Tests: `run_regress.sh` runs `test_cmds_all`, `test_args`, `test_rx`, `test_rx_cksum` and `test_esp_net` on
  `z80boardsim` (`REGRESS_SKIP_Z80BOARD=1` skips them).  Most tests also run with `TIZIX_ARCH=z80-tkboard`.
- Real board: write `boot.rom` with a ROM writer, and `sdcard.img` to the whole card (`dd ... bs=512`, or Rufus
  "DD image").  `make ARCH=z80-tkboard flash` prints these steps.  Check the device name with `lsblk` before `dd`.
- `rx` (XMODEM) updates files on the card without taking it out.
- WiFi: `net &` starts the daemon; `wifi` passes AT lines to the ESP (for example to join an access point); then `telnet`,
  `tzftp`, `ntpdate` work as on `z80-z80pack`.  `test_esp_net` puts `python/at_modem.py` on port 8080 in the ESP's place.
- After power-on the console shows a countdown and `BOOTING NOW !` before the shell; this gives the PC time to open the
  USB serial port.

## Open issues

Provisional:
- The tick rate: GP5 is a level signal low for 500us, so the ISR may run several times in a row.  `TICK_HZ` has not been
  calibrated; the clock is meant to be set by `ntpdate`.

Known:
- The ROM has only a few bytes left; new kernel code usually means moving something out to a command.
- The receive ring has no full check: a burst of more than 256 bytes overwrites unread bytes.
- `arch/z80-tkboard/esp/tzesp_at` (firmware for an SPI link to the ESP) and `espspi.s` are left from the SPI version; the
  board now uses the UART and stock ESP-AT.  The header of `python/test_esp_net.py` still describes the SPI link.
