# ESP32-S3 (arch/esp32-s3)

tizix on an ESP32-S3: Xtensa LX7 dual core, 512KB SRAM, 8MB flash, UART0 console at 115200bps, a 3MB FAT16 disk in the flash.
It is bare metal like the ESP32 port and shares most of its code (`arch/esp32-wroom-32e`): core 0 runs the kernel, the shell and WiFi, and core 1 runs scripts started with `tzsh -b FILE`.
It boots on the real board to the shell, with FAT, WiFi, the MCP server, `/dev/gpio/N`, `/dev/rgb` and the `esp32d` peripherals.
The regression suite runs on Espressif's QEMU (`qemu-system-xtensa -machine esp32s3`) as part of `python/run_regress.sh`; QEMU has no second core and no WiFi.
Read [../esp32-wroom-32e/README.md](../esp32-wroom-32e/README.md) first: this page covers what differs on the S3.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Build output | `make -C arch/esp32-s3` → `build/arch/esp32-s3/obj/flash.bin` | `kernel.img` and `disk.img` merged by `esptool merge-bin`.  4MB without WiFi, 8MB with it. |
| Boot | chip ROM, `link-kernel.ld` | The ROM's first stage loader reads the esptool image at flash 0x0 (0x1000 on the ESP32) and copies its segments to SRAM.  No second stage loader. |
| Kernel start | `../esp32-wroom-32e/crt0.S`, `kmain.c` | The shared vector table and exception entry.  `kmain.c` stops the watchdogs, sets the clock, arms the tick, starts core 1 waiting, and enters the shared `init()`. |
| Clock | `clock.c` | Moves the CPU from the ROM's 20MHz onto the PLL at boot: 240MHz by default (`CPU_MHZ=240`, 160 or 80; 0 = stay on the ROM clock). |
| Console | `console.c` | UART0 on GPIO 43 / 44, polled for output, with a 1024-byte receive ring fed by the UART interrupt (CPU interrupt 9), the tick and the flash code.  Same design as the ESP32; the registers differ. |
| Disk | `../esp32-wroom-32e/diskio.c` | FatFs on the SPI flash (0x100000, 3MB) through the ROM flash functions; `link-kernel.ld` gives their S3 addresses. |
| Timer | `kmain.c` | CCOMPARE0 (CPU timer 0, interrupt 6), `TICK_HZ=100`, counted from the CPU clock that `clock.c` reached. |
| Command loader | `../esp32-wroom-32e/loader.c`, `tools/mkcmd.py` | The same `TZX1` format and three-link relocation as the ESP32, with the S3 slot addresses. |
| Second core | `../esp32-wroom-32e/subcore.c`, `subcore_s.S` | Core 1 runs one `tzsh -b` script at a time; `subcore.c` has the S3 register addresses under `ARCH_ESP32S3`. |
| GPIO | `gpio_hw.c`, `src/gpiodev.c` | `/dev/gpio` and `/dev/gpio/N` with the S3 registers.  GPIO 0-21 and 26-48 exist. |
| Peripherals | `cmd/esp32io.h`, `cmd/romcall.S`, `../esp32-wroom-32e/cmd/` | `esp32d` and the `esp32-*` commands are the ESP32's sources; `cmd/esp32io.h` supplies the S3 registers and pin rules.  `romcall.S` lets `esp32d` call a ROM function (the ADC's analog I2C writes). |
| RGB LED | `src/dev.c`, `../esp32-wroom-32e/cmd/rgb.c` | `/dev/rgb`, default GPIO 48.  See [../esp32-wroom-32e/dev-rgb.md](../esp32-wroom-32e/dev-rgb.md). |
| Network | `../esp32-wroom-32e/net/`, `net_s3.c` | The ESP32's WiFi, lwIP and TLS code, linked with the S3 libraries.  `net_s3.c` adds what the S3 libraries need on top. |
| Board tools | `tools/hwbridge.py`, `tools/hwrun.py` | `hwbridge.py` is the Linux relay for the tests on the board (as `hwbridge.ps1` on Windows).  `hwrun.py` resets the board and types commands, like `qrun.py` does for QEMU. |

Flash layout:

| Offset | Content |
| --- | --- |
| 0x000000 | `kernel.img` (RAM segments, in esptool format) |
| 0x100000 | `disk.img`, FAT16, 3MB |
| 0x400000 | `drom.bin`, mapped by the cache to 0x3C100000 (WiFi build only) |
| 0x440000 | `irom.bin`, mapped by the cache to 0x42000000 (WiFi build only) |

Memory map (SRAM1 is seen at two addresses: data bus 0x3FC88000 and instruction bus 0x40378000, IBUS = DBUS + 0x6F0000):

| Address (data bus) | Use |
| --- | --- |
| 0x3FC88000, 48KB | Kernel code (IBUS 0x40378000) |
| 0x3FC94000, 64KB | Kernel data, BSS and stack |
| 0x3FCA4000, 80KB | Process code, five 16KB blocks (IBUS 0x40394000) |
| 0x3FCB8000, 80KB | Process data, five 16KB blocks |
| 0x3FCCC000-0x3FCE96FF, 117KB | Heap for the WiFi libraries |
| 0x3FCE9700- | ROM stacks, BSS and data: not touched |
| 0x40370000, 32KB (SRAM0) | Left to the instruction cache |
| 0x3FCF0000, 64KB (SRAM2) | Left to the data cache |

A slot is one 16KB code block plus one 16KB data block.  `PLAT_NSLOT=6` (slot 0 = the kernel and init), as on the ESP32.

## Implementation notes

- **One code base for two chips.**  The S3's LX7 has the same vector layout, register windows, loop registers and
  CCOMPARE0 on interrupt 6 as the ESP32's LX6.  So `crt0.S`, `loader.c`, `diskio.c`, `subcore.c`, the command start code,
  the linker script for commands and `mkcmd.py` are built from `arch/esp32-wroom-32e`.  This directory only holds the
  memory map, ROM addresses, watchdogs, clock, UART and GPIO registers.
- **Code is loaded through the instruction bus.**  `loader.c` writes command code straight to the IBUS addresses with 32-bit
  stores.  That works on the chip, and QEMU's S3 model needs it: there the two bus ranges are separate memories, so code
  written through the data bus alias is not seen by instruction fetch.
- **Our own PLL setup.**  The ROM leaves the CPU on XTAL/2 = 20MHz.  `clock.c` does the PLL part of ESP-IDF's clock code:
  it powers the BBPLL at 480MHz, raises the core voltage for 240MHz from the eFuse calibration, and switches the CPU over.
  UART0 is moved to the 40MHz crystal so the baud rate stays 115200 whatever the CPU clock.  In QEMU the PLL never locks,
  so the CPU stays on the ROM clock.
- **The super watchdog.**  On a flash boot the ROM leaves the RTC watchdog, the TIMG0 watchdog and the super watchdog
  running.  The super watchdog cannot be stopped, so `kmain.c` turns on its hardware auto feed.
- **Different protected pins.**  GPIO 22-25 do not exist.  26-37 (the SPI flash and the octal PSRAM of the R8 modules) and
  43 / 44 (the console UART) are refused.
- **Different default pins.**  The S3 has no GPIO 22 or 23, so the defaults move: I2C SDA 8 / SCL 9, SPI SCK 12 / MOSI 11 /
  MISO 13 / CS 10, the RGB LED on GPIO 48.  The ADC handles ADC1 only, GPIO 1-10, read by the RTC controller; the values
  are not calibrated.
- **Timing from the clock registers.**  `esp32d` reads the CPU clock from the clock registers for the WS2812 pulses and the
  bit-banged I2C / SPI delays.  The WiFi layer's microsecond clock asks the ROM for the CPU frequency, since it is not
  80MHz here.
- **WiFi code from flash, with the MMU set up by hand.**  As on the ESP32, the WiFi libraries run from flash through the
  cache.  On the S3 a RAM app must also call `ROM_Boot_Cache_Init` and give the instruction cache its memory (16KB in
  SRAM0); without it the instruction bus read zeros.  The caches are stopped around every flash read, write and erase.
- **What the S3 WiFi needed besides.**  The WiFi power domain is off after reset and must be turned on before the WiFi
  init, and the modem clock bits must be set; without either the MAC never answers.  The S3 libraries' default buffer
  settings left too little heap for TLS, so the build uses dynamic TX buffers and an RX block-ack window of 6.
- **ESP-IDF's interrupt allocator, fed by the kernel.**  The S3's prebuilt mbedtls drives the AES, SHA and RSA engines
  with DMA and completion interrupts, allocated through ESP-IDF's `intr_alloc.c`.  `net_s3.c` answers its FreeRTOS hooks
  (`xt_*`) from the kernel's own interrupt table, so the interrupts the kernel uses are seen as taken.  `esp_timer` is
  done with the WiFi layer's own timers.
- **The second core.**  `tzsh -b` works as on the ESP32: core 1 interprets, a proxy on core 0 makes the system calls.
  QEMU's S3 does not model core 1, so there the script runs as an ordinary background process; `test_subcore` checks
  that both give the same result.

## Running it

- How to get the tools and build, step by step: [Building the released machines](https://tk-developer-oss.github.io/tizix/docs/building.html#esp32).
- Tools: `xtensa-esp32s3-elf-gcc`, `esptool`, and Espressif's QEMU fork (`-machine esp32s3`) for `run` and the tests.
- WiFi is optional.  The Makefile builds with WiFi when it finds the S3 libraries of Arduino-ESP32 3.3.2 in
  `~/tools/esp32s3-wifi-blobs` (override with `WIFI_BLOBS=`, or `WIFI=0`), and lwIP 2.2.0 in `~/tools/lwip-2.2.0`
  (`LWIP_DIR=`).  Neither is in this repository.  With WiFi the image is 8MB and needs an 8MB flash.
- `make -C arch/esp32-s3 run` boots `flash.bin` in QEMU (Ctrl-A x to quit).  The banner prints the CPU clock reached.
- `make -C arch/esp32-s3 test CMDS="'ls /' ps"` types commands in QEMU (the ESP32's `tools/qrun.py` with
  `QEMU_MACHINE=esp32s3`).
- The regression: `python/run_regress.sh` runs the same tests as for the ESP32 (the flat-32 set plus `test_esp32d`,
  `test_multislot`, `test_dev_gpio`, `test_subcore`).  `REGRESS_SKIP_ESP32S3=1` skips it; it is also skipped if the
  compiler or QEMU is missing.
- On the board: `make -C arch/esp32-s3 flash PORT=...` writes `kernel.img` at 0x0, the disk, and the WiFi parts.  The
  console is the board's "UART" USB port (the USB serial chip on UART0), not the chip's own USB.
- Tests on the board: set `TIZIX_HW=<TCP port>` and run `tools/hwbridge.py [-p SERIAL] TCPPORT`.  It resets the board
  (RTS = EN, DTR keeps IO0 high) at each connection.  `tools/hwrun.py [-p SERIAL] CMD...` types commands without a test.
- WiFi, `/etc/wifi`, `mcpd`, `esp32d` in `etc/rc`, the network commands and `/root/tzsh` are as on the ESP32.
- GPIO: `echo 1 > /dev/gpio/4`, `cat /dev/gpio/4`, `ls /dev/gpio`.  RGB LED: `echo 0 20 0 > /dev/rgb`, or
  `tzsh /root/tzsh/rgb.sh cyan`.  Details: [../esp32-wroom-32e/dev-rgb.md](../esp32-wroom-32e/dev-rgb.md).

## Open issues

Provisional:
- QEMU has no second core and no WiFi, and does not model the GPIO, so those parts are checked only on the board.
- The colour order on `/dev/rgb` is G, R, B, as nearly all WS2812 parts expect; a board with another order would show
  red and green swapped.

Known:
- The network code is the ESP32's, so the same limits apply: one TCP connection for the whole system, and no NVS.
- Only one script runs on core 1 at a time; a second `tzsh -b` runs on core 0.

Not done: PSRAM (8MB on the S3R8 modules, not mapped), USB OTG, a strip of several WS2812s, PWM / ADC / I2C / SPI under
`/dev` (planned).
