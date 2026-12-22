# Raspberry Pi Pico W (arch/rpi-pico)

tizix on a Raspberry Pi Pico W: RP2040, dual Cortex-M0+, 264KB SRAM, an optional SD card on SPI0, console on the USB serial port (USB CDC).
The root is the FAT SD card if one is present, otherwise a 1MB writable FAT inside the Pico's own flash, so no SD card is required.
It works on the real board (only the original Pico W has been tried) and boots to the shell, with the pins under `/dev/gpio/N`.
There is no regression suite in `python/`; `tools/run_test_boot.sh` checks the boot on the rp2040js emulator, and some of its stages fail by design (see Open issues).
This port is not yet a multitasking tizix: external commands are not loaded, and only the shell built into the kernel runs.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Build output | `make ARCH=rpi-pico` → `kernel.uf2` (copied to the top of the tree) and `arch/rpi-pico/sdcard.img` (32MB) | The Makefile drives CMake and the Pico SDK for the kernel (`CMakeLists.txt`), and builds the commands and the SD card image with `../common-gcc.mk`. |
| Boot | `kmain.c` | Core 0 starts USB CDC, waits up to 3 seconds for a host, prints a banner and counts down 16 seconds (press `x` for the XMODEM SD flasher).  Then it starts the tick, brings up the CYW43 WiFi chip in STA mode, and launches core 1. |
| Core 0 | `kmain.c` | A loop that polls the WiFi chip (`cyw43_arch_poll`) and blinks the LED. |
| Core 1 | `kmain.c` | tizix: FAT mount, VFS and drivers, then the shell (`sh()`) called directly. |
| Console | `console.c` | The Pico SDK's stdio over USB CDC, with a one-character look-ahead. |
| Disk | `diskio.c`, `flashfs.S`, `tools/mkflashfs.sh` | An SD card on SPI0 (MISO GP16, CS GP17, SCK GP18, MOSI GP19; 100kHz to start, then 25MHz).  Without one, a FAT12 image built into the firmware. |
| SD flasher | `xmodem_flash.c` | XMODEM (CRC) receiver that writes the image raw to the SD card from sector 0, then reboots. |
| Timer | `kmain.c` | Hardware alarm 0, `TICK_HZ=100` by default.  It only advances the tick; there is no context switch. |
| Built-in commands | `pcmd.c`, `src/builtin.c` | `ls mkdir rm mv cp touch df sync uptime` in the kernel; `echo` and `cat` in `src/builtin.c`.  Output goes through `kprintf`, so redirection works. |
| GPIO | `gpio_hw.c`, `src/gpiodev.c` | `/dev/gpio` is a directory: `ls /dev/gpio` lists the pins, `cat /dev/gpio` shows each pin's direction and value, and `/dev/gpio/N` is one pin.  The same words and output as `esp32-gpio` and the ESP32 ports' `/dev/gpio`. |
| Command loader | `loader.c` | Stubs only: `plat_load` returns 0. |
| Boot test | `tools/test_boot.js`, `tools/run_test_boot.sh` | Runs `kernel.uf2` on rp2040js and checks the USB CDC output stage by stage. |

Memory map: the sources do not give one beyond the Pico SDK's default layout.  `plat.h` sets four slots of 32KB at 0x20020000;
the command linker script (`user/cmd.ld`) limits a command's image plus BSS to 0x7800 bytes.

## Implementation notes

- **Two cores with separate jobs.**  Core 0 keeps the hardware and the WiFi chip alive; core 1 runs tizix.  This keeps the
  CYW43 polling out of the kernel.
- **A root with no SD card.**  `flashfs.S` includes a 1MB FAT12 image (`/bin /etc /root /root/tzsh /var/log /tmp`) in the
  firmware, on a 4KB boundary.  FatFs writes 512-byte sectors, but flash is erased in 4KB and written in 256 bytes, so
  `diskio.c` keeps one 4KB block in RAM and writes it back on `f_close` / `f_sync` or when another block is needed.
- **The same layout on the SD card.**  `sdcard.img` and the flash FAT have the same directories.  The `tzsh` example
  scripts go to `/root/tzsh`; `/usr/share` is no longer made.
- **Both cores stop during a flash write.**  XIP stops while the flash is erased or written, so the write goes through
  `flash_safe_execute`.  Core 0 calls `flash_safe_execute_core_init` before core 1 starts, so it can be paused.
- **One-character look-ahead on input.**  Testing for a character with `getchar_timeout_us(0)` consumes it, which dropped
  every other key on the real board.  `con_rx_ready` now keeps the character it read for the next `con_getc`.
- **Commands built into the kernel.**  Because the loader is a stub, the file commands live in the kernel (`pcmd.c`), so
  the board is usable without external programs.  The built-in `echo` and `cat` exist so that `/dev/gpio` can be used with
  no SD card and no external commands.
- **One GPIO grammar for all ports.**  `src/gpiodev.c` holds the words and the output; `gpio_hw.c` only supplies the pin
  hooks.  Writing `1`, `0`, `toggle` or `in up` / `in down` to `/dev/gpio/N` works as on the ESP32 ports and the `mcu/`
  ports.  The old `/dev/gpioN` form is gone.
- **Protected pins.**  GPIO 16-19 (the SD card SPI) and 23 / 24 / 25 / 29 (the CYW43 WiFi chip; 25 is its SPI CS) are
  refused.  An output pin reads back the value it drives, not the pad, so `toggle` and the emulator agree.
- **The emulator test adds what rp2040js lacks.**  rp2040js 1.4.0 has only core 0.  `tools/rp2040js-multicore.js` adds core
  1, the SIO FIFO, CPUID and SEV without changing rp2040js.  `tools/rp2040js-sdcard.js` puts a minimal SD card (SPI mode,
  single block read and write) on SPI0.  The test judges only by expected strings in the output.

## Running it

- Tools: `arm-none-eabi-gcc`, CMake and the Pico SDK (`PICO_SDK_PATH`).  The SDK headers are needed for the commands too.
  The Pico SDK's `new_delete.cpp` needs the newlib C++ library for arm-none-eabi.
- `make ARCH=rpi-pico` builds `kernel.uf2` and `sdcard.img`.
- Flash: hold BOOTSEL while plugging the Pico in and copy `kernel.uf2` to the drive that appears.  With `picotool`,
  `picotool load -f -x kernel.uf2` does it without BOOTSEL.
- Flashing a new `kernel.uf2` resets the built-in flash FAT to the image in the build.  Files written there are lost.
- The console is the USB serial port; any terminal program will do.
- SD card: write `sdcard.img` with `dd`, or press `x` during the 16-second countdown and send it by XMODEM (CRC).  The
  flasher writes from sector 0 and reboots, so the card does not have to come out.
- `BOOT_COUNTDOWN_SEC` changes the countdown (CMake `-DBOOT_COUNTDOWN_SEC=1`).
- Boot test: from `arch/rpi-pico`, `sh tools/run_test_boot.sh`.  It builds a 1-second countdown variant in `build-test/`
  and runs `node tools/test_boot.js`.  It needs `tools/bootrom.bin` (the RP2040 B1 boot ROM, or `RP2040_BOOTROM=`) and
  rp2040js in `tools/node_modules`; neither is in the repository.  `TEST_CMDS` (separated by `;`) replaces the commands
  it types after the prompt.
- GPIO: `echo 1 > /dev/gpio/5`, `cat /dev/gpio/5`, `echo toggle > /dev/gpio/5`, `cat /dev/gpio`, `ls /dev/gpio`.
- When the root is the flash FAT, the kernel does not write the boot log.

## Open issues

Provisional:
- The boot test cannot pass every stage on rp2040js: it has no CYW43 (`Failed to start CYW43`), and running external
  commands (`rc: started`) fails while `plat_load` is a stub.  These stages are reported as FAIL on purpose.

Known:
- No context switch: the PendSV handler was removed because it could not be built for the M0+ and was incomplete.  The
  timer only advances the tick.
- External commands do not run (`no free block`), so `/etc/rc` lines that need them fail, and `tzsh` and the scripts in
  `/root/tzsh` cannot be run yet.
- `pico_wifi_late_init` is a stub: the WiFi chip is started in STA mode, but there is no network for tizix.
- `/dev/fda` and `/dev/fdb` exist only when the SD card mounted.
- The board has no RGB LED, so there is no `/dev/rgb` on this port.

Not done: loading external commands, preemption, networking, other boards of the Pico family (planned), a
regression suite in `python/`.
