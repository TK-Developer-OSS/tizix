# ESP32 (arch/esp32-wroom-32e)

tizix on a single ESP32 (ESP32-WROOM-32E): Xtensa LX6 dual core, 520KB SRAM, 4MB SPI flash with a 3MB FAT16 disk in it, UART0 console at 115200bps.
It is bare metal: no ESP-IDF, no FreeRTOS.  The PRO CPU (core 0) runs the kernel, the shell and WiFi; the APP CPU (core 1) only runs scripts started with `tzsh -b FILE`.
It boots on the real board to the shell, with FAT, WiFi (DHCP, TCP, TLS, NTP), the MCP server, `/dev/gpio/N`, `/dev/rgb` and the peripheral commands.
The regression suite runs on Espressif's QEMU (`qemu-system-xtensa -machine esp32`) as part of `python/run_regress.sh`; WiFi is real hardware only.
The ESP32-S3 port is a separate ARCH that shares most of this code: see [../esp32-s3/README.md](../esp32-s3/README.md).

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Build output | `make ARCH=esp32-wroom-32e` → `build/arch/esp32-wroom-32e/obj/flash.bin` | One 4MB image for QEMU and the board: `kernel.img`, `drom.bin`, `irom.bin` and `disk.img`, merged by `esptool merge-bin`. |
| Boot | chip ROM, `link-kernel.ld` | The ROM's first stage loader reads the esptool image at flash 0x1000 (the seat of the second stage boot loader) and copies its segments to IRAM / DRAM.  tizix sits there directly, so there is no second stage loader. |
| Kernel start | `crt0.S`, `kmain.c` | The vector table, the exception entry (timer, `syscall`, context switch).  `kmain.c` stops the watchdogs, arms the tick, starts core 1 waiting, and enters the shared `init()` (FAT mount, then `/bin/sh.bin`). |
| Console | `console.c` | UART0, transmit polled.  Receive goes through a 1024-byte software ring in front of the 128-byte hardware FIFO, fed by a UART interrupt, the tick and the flash code. |
| Disk | `diskio.c` | FatFs on the module's own SPI flash (0x100000, 3MB), through the ROM's `esp_rom_spiflash_*` functions.  No SD card. |
| Timer | `kmain.c` | CCOMPARE0 (CPU timer 0, interrupt 6, level 1).  `TICK_HZ=100` by default. |
| Command loader | `loader.c`, `tools/mkcmd.py` | External commands in our own `TZX1` format with a relocation table.  A command too big for one slot gets several consecutive slots. |
| Second core | `subcore.c`, `subcore_s.S` | Core 1 waits for one `tzsh -b` script at a time.  A proxy in the script's slot on core 0 makes its system calls. |
| GPIO | `gpio_hw.c`, `src/gpiodev.c` | `/dev/gpio` (a directory: `ls /dev/gpio` lists the pins, `cat /dev/gpio` shows direction and value) and `/dev/gpio/N` for one pin, in the kernel. |
| RGB LED | `src/dev.c`, `cmd/rgb.c` | `/dev/rgb`: the kernel checks `R G B [PIN]` and passes it to `esp32d` by mailbox.  See [dev-rgb.md](dev-rgb.md). |
| Network | `net/` | The WiFi binaries from Espressif run under our own small OS layer (`net/osal.c`, `net/osi.c`), with lwIP 2.2.0 (NO_SYS, raw API) and the prebuilt mbedtls.  One TCP connection at a time (`net/knet.c`), DNS and ping (`net/kquery.c`), TLS (`net/ktls.c`). |
| Peripherals | `cmd/` | The resident `esp32d` daemon owns PWM, ADC, I2C, SPI and the WS2812 LED.  `esp32-gpio`, `esp32-pwm`, `esp32-adc`, `esp32-i2c`, `esp32-spi`, `esp32-rgb` send it a request by mailbox and print the reply. |
| MCP server | `user/mcpd.c`, [mcp.md](mcp.md) | `mcpd [PORT]` (default 8000) lets an AI client drive the board over WiFi.  The line in `etc/rc` is commented out. |
| Scripts | `user/tzsh/*.sh` → `/root/tzsh` | The example and regression scripts for `tzsh`, among them `rgb.sh` and the `sub_*.sh` scripts for `tzsh -b`. |
| WiFi experiment | `wifi/` | The standalone image used to bring up the WiFi driver before it went into tizix.  Not part of the build. |

Flash layout (4MB):

| Offset | Content |
| --- | --- |
| 0x001000 | `kernel.img` (RAM segments, in esptool format) |
| 0x040000 | `drom.bin`, mapped by the cache to 0x3F400000 (WiFi build only) |
| 0x070000 | `irom.bin`, mapped by the cache to 0x400D0000 (WiFi build only) |
| 0x100000 | `disk.img`, FAT16, 3MB |

Memory map:

| Address | Use |
| --- | --- |
| 0x40080000-0x4008BFFF | IRAM: kernel code (three 16KB instruction blocks) |
| 0x4008C000-0x4009FFFF | IRAM: process code, five 16KB blocks |
| 0x3FFAE000-0x3FFAFFFF | Used by the ROM |
| 0x3FFB0000-0x3FFCBFFF | DRAM: kernel data, BSS and stack (112KB) |
| 0x3FFCC000-0x3FFDFFFF | DRAM: process data, five 16KB blocks |
| 0x3FFE0000- | SRAM1: the ROM loader's work area and stack, not used |
| 0x3F400000, 0x400D0000 | Flash mapped through the cache: the WiFi libraries (WiFi build only) |

A slot is one 16KB code block plus one 16KB data block.  `PLAT_NSLOT=6` (slot 0 = the kernel and init).

## Implementation notes

- **Code and data live apart.**  DRAM cannot execute, and IRAM only takes 32-bit accesses, so it cannot hold byte-read
  `.rodata`.  Each process gets a code block in IRAM and a data block in DRAM.  The loader writes IRAM a word at a time,
  and the build uses `-fno-tree-loop-distribute-patterns` so copy loops do not turn into `memcpy`.
- **Relocation by linking three times.**  Xtensa code keeps absolute addresses in literal words read by `l32r`; calls and
  branches are PC-relative.  `tools/mkcmd.py` links each command at the base address, with the code moved, and with the data
  moved, and the words that changed become the relocation table.  It reads no linker relocations and stops on any word
  that changed by the wrong amount.  The loader only adds offsets; it never rewrites instructions.
- **Multi-slot processes.**  `plat_need` counts the blocks the code and the data need (data includes BSS, argv and a
  minimum 2KB stack) and takes that many consecutive slots.  The relocation table's 14-bit word index limits a command to
  four slots (64KB).
- **Windowed ABI in the kernel, call0 in the commands.**  The WiFi binaries and the ROM use the windowed ABI, so the kernel
  does too.  Commands stay call0; they enter by the `syscall` exception, so the two never mix.  Before a context switch,
  `crt0.S` spills all live register windows to their stacks, as FreeRTOS does on Xtensa.  The frame keeps 16 bytes below
  the interrupted SP free, as the windowed ABI reserves them for the caller's a0-a3.
- **Interrupts run on their own stack.**  The C part of an interrupt runs on a 2KB `irq_stk`; only the frame goes on the
  interrupted process's stack.  Before this, an interrupt at the deepest point of `tzsh` overwrote its argv strings.
  `tzsh` is also built with `TZSH_SMALL` (smaller token and variable tables) to leave its stack more room.
- **The second core runs scripts only.**  `tzsh -b FILE` starts `tzsh -B FILE` in the background and returns at once.
  That process reads and parses the script, then makes syscall 60.  If core 1 is free, core 1 takes the process's frame and
  goes on interpreting.  On core 0 the same slot turns into a proxy (`proxy_loop`): each system call core 1 makes is posted
  in a shared block, and the proxy makes it on core 0 as that slot, with its directory and redirections.
- **Why a proxy.**  The kernel, FatFs, lwIP and `esp32d` are only ever touched by core 0, so none of them needs a lock.
  Core 1 runs with interrupts off and waits by spinning for each answer.  A script that makes no system calls runs at full
  speed there.
- **Stopping core 1.**  When the slot is killed, core 1 may be in a loop with no system calls, so it is stalled, reset and
  started again from `c1_start`.  A fault on core 1 ends the script with exit code 139 and prints
  `tzsh -b: fault on core 1: ...`.  If core 1 is busy (a second `tzsh -b`), the script runs as an ordinary background
  process on core 0.
- **Redirection belongs to its process.**  A redirection belongs to the process that set it up and its children, so a
  background `>` no longer swallows the foreground's output.  This is in the shared code of the flat 32-bit ports.
- **No lost input during flash work.**  Flash erase and write run with interrupts off, while the UART keeps receiving.
  Reads and writes go in 256-byte chunks, and the FIFO is moved to the ring between chunks.  Before this, `rx` got a NAK
  on every block on the real board (QEMU's flash is instant, so it never showed there).  A 4KB erase is still one ROM
  call.
- **UART receive interrupt.**  With WiFi running, interrupts can be off long enough for 100 arrow keys (300 bytes) to
  overflow the FIFO.  The UART raises an interrupt at 64 bytes or after a short gap, and the ISR moves the FIFO to the ring.
- **Flash writes are read-modify-write.**  FatFs writes 512-byte sectors, but the flash erases in 4KB.  `diskio.c` reads the
  4KB, patches it, erases and writes it back.  Wear is not handled.
- **WiFi without an RTOS.**  The WiFi driver's threads run as cooperative threads inside slot 0 (`net/osal.c`, 1ms tick).
  The idle loop of slot 0 (`PLAT_IDLE`) gives them their turn, runs the lwIP timers, then yields to the other slots.
  Command syscalls only post requests and copy ring data; only slot 0 touches lwIP, so nothing fights over it.
- **WiFi code runs from flash.**  The WiFi libraries do not fit in IRAM, so they run from flash through the cache MMU, which
  `kmain.c` sets up itself, because the ROM loader only loads RAM segments.  The cache is stopped during flash reads and
  writes, so anything that runs then (disk, console, libgcc) stays in IRAM.  The ROM flash functions are called under
  `tizix_` names, because the ESP-IDF replacements in `libesp_rom.a` live in flash and crashed with the cache off.
- **The clock.**  The ROM leaves the CPU on the 40MHz crystal.  Only when WiFi starts does `kmain.c` switch to the 80MHz PLL
  (borrowing ESP-IDF's `rtc_clk_init`), then fixes the UART divider and re-arms the tick.  QEMU stops on this switch, so the
  regression runs at 40MHz without `/etc/wifi`.
- **GPIO in the kernel, the rest in a user daemon.**  `/dev/gpio` is served by the kernel (`gpio_hw.c`), with the same
  register code and pin rules as `esp32d` (`cmd/esp32io.h`), so `/dev/gpio` and `esp32-gpio` agree.  Reading a pin
  sets only its input enable, never its function, so pins `esp32d` drives as PWM, I2C or SPI keep working.  An output
  reads back the value it drives.
- **`/dev/rgb` through the daemon.**  A WS2812 needs 24 pulses of about 1.25 us with no gap, which a system call per bit
  cannot give.  The kernel only checks the numbers and posts the request to the mailbox `esp32d`; `esp32d` sends the
  pulses with interrupts off, timed from the CPU clock it reads from the clock registers (40 or 80MHz).
- **Peripherals in a user daemon.**  The kernel only provides the mailbox.  `esp32d` touches the registers; the
  `esp32-*` commands are all `cmd/client.c` built with a different device name.  Long jobs (PWM that keeps running, many
  ADC reads) stay in the daemon, so the command returns at once.  I2C and SPI are bit banged on any pins.
- **Protected pins.**  GPIO 6-11 (the SPI flash) and 1 / 3 (the console UART) are refused.  34-39 are input only.  The ADC
  only handles ADC1 (GPIO 32-39), because WiFi uses ADC2.
- **Network messages go to the log.**  WiFi and network events are queued and written to `/var/log/message` from the slot 0
  idle loop, not printed, because they broke into the prompt.  A lost link is retried every 5 seconds.

## Running it

- How to get the tools and build, step by step: [Building the released machines](https://tk-developer-oss.github.io/tizix/docs/building.html#esp32).
- Tools: Espressif's `xtensa-esp32-elf-gcc` (crosstool-NG, GCC 16.1.0), `esptool`, and Espressif's QEMU fork for `run`
  and the tests.
- WiFi is optional.  The Makefile builds with WiFi when it finds Espressif's WiFi libraries and ESP-IDF headers (from
  Arduino-ESP32 3.3.2) in `~/tools/esp32-wifi-blobs` and lwIP 2.2.0 in `~/tools/lwip-2.2.0`.  Override with `WIFI_BLOBS=` /
  `LWIP_DIR=`, or pass `WIFI=0`.  Neither is in this repository.
- `make -C arch/esp32-wroom-32e run` boots `flash.bin` in QEMU (Ctrl-A x to quit).
- `make -C arch/esp32-wroom-32e test CMDS="'ls /bin' ps"` types commands in QEMU and prints the output (`tools/qrun.py`).
  It writes to a copy of the image, so `flash.bin` is not changed.
- The regression: `python/run_regress.sh` runs the shared flat-32 tests plus `test_esp32d`, `test_multislot`,
  `test_dev_gpio` and `test_subcore` on QEMU.  `REGRESS_SKIP_ESP32=1` skips it; it is also skipped if the compiler or
  QEMU is missing.  QEMU does not model the GPIO, so `test_dev_gpio` checks pin values only on the board.
- On the board: `esptool --chip esp32 -p PORT write-flash 0x0 flash.bin`.  `make ... flash PORT=...` writes the
  same pieces separately, but the Makefile marks it untested.
- Tests on the board: set `TIZIX_HW=<TCP port>`.  The test then starts `python/hwrelay.py`, and a relay that holds the
  serial port (`tools/hwbridge.ps1` on Windows, `arch/esp32-s3/tools/hwbridge.py` on Linux) connects to it, resets the
  board (RTS = EN) and passes the bytes through.  It assumes the DevKit auto-reset circuit.  Write the disk to the board
  before the test.
- WiFi: put `/etc/wifi` on the disk, one `key=value` per line: `ssid=`, `psk=`, and optionally `ip=` (fixed IP, or `dhcp`),
  `mask=`, `gw=`, `dns=`, `ntp=` (default `pool.ntp.org`).  Without the file, WiFi is not started.  The password is stored
  in plain text on the flash.
- `etc/rc` starts `esp32d &`.  Uncomment `mcpd &` to start the MCP server; see [mcp.md](mcp.md) for registering a client.
- GPIO: `echo 1 > /dev/gpio/4`, `cat /dev/gpio/4`, `echo toggle > /dev/gpio/4`, `echo in up > /dev/gpio/4`,
  `ls /dev/gpio`.  The old `/dev/gpioN` form is gone.
- The RGB LED: `echo 0 20 0 > /dev/rgb` (R G B, 0-255, optional PIN; default GPIO 16, where the WS2812 sits on the
  Freenove ESP32-WROOM-32E board).  `esp32d` must be running.  Details: [dev-rgb.md](dev-rgb.md).
- Scripts: `tzsh FILE` runs a script in the foreground; `tzsh -b FILE` runs it on core 1 and returns.  It shows in `ps` as
  `tzsh -B ...`; `kill N` stops it.  `tzsh /root/tzsh/rgb.sh cyan` takes the old `esp32-rgb` arguments, colour names
  included, and writes `/dev/rgb`.
- `esp32-rgb` still works and also defaults to GPIO 16.  I2C defaults to SDA 21 / SCL 22, SPI to SCK 18 / MOSI 23 /
  MISO 19 / CS 5; `-p` changes them.
- Network commands in `/bin`: `telnet nettest ifconfig netstat hostname ping dig host nslookup curl arp nc route mcpd`.  `curl` does https with
  certificate checks, so the clock must be set (by SNTP) first.

## Open issues

Provisional:
- QEMU lets through misaligned 32-bit accesses and byte accesses to IRAM, which fault on the chip.  A pass on QEMU does
  not prove the code on the board.
- The flash write protection is never cleared (the ROM has no usable unlock function).  If a module has the protection
  bits set, the status register must be written by our own code.
- A 4KB erase still runs as one ROM call with interrupts off.  The erase time was not measured; on slow flash the UART FIFO
  may still overflow during it.
- `make flash` is untested.
- PWM frequencies assume the 80MHz APB clock, so they are off when WiFi has not been started.  The ADC mV value is not
  calibrated.
- `/dev/rgb` sends the bytes as G, R, B, which nearly all WS2812 parts expect.  A board with an RGB-order part would show
  red and green swapped; none has been reported.

Known:
- One TCP connection for the whole system.  While `mcpd` listens, the other network commands cannot be used.
- No NVS: the PHY is calibrated again at every start.
- Only one script runs on core 1 at a time; a second `tzsh -b` runs on core 0.  Core 1 only interprets: every file,
  device or command it uses is done by core 0, so a script heavy in system calls gains little.
- Why QEMU got slower (some regression tests failed) when the cache was mapped at every boot is not known; it is now
  mapped only when WiFi starts.
- Why QEMU stops on the PLL switch is not known.
- A version that sent the erase command to SPI1 itself (to drain the FIFO while waiting) broke writes; the cause is not
  found.

Not done: a strip of several WS2812s on `/dev/rgb`, PWM / ADC / I2C / SPI under `/dev` (planned; they are still the
`esp32-*` commands), an SD card, flash wear levelling, WiFi in QEMU, general processes on core 1.
