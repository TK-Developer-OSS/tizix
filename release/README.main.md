# tizix

A small preemptive multitasking OS, written from scratch, for machines without an MMU. It is UNIX-like: a shell with pipes and background jobs, a FAT file system, `/dev`, and a real `vi`. On the Z80 it runs in 32KB of RAM. Inspired by [FUZIX](https://github.com/EtchedPixels/FUZIX), coded by AI.

This is the branch `main`, the official release. It holds ten machines: the default target, which is a simulator, and nine that have run on real hardware. The others are [still in development](#still-in-development), in the branch `dev`.

## Released

| ARCH | Machine | How it is checked |
|---|---|---|
| [`z80-z80pack`](docs/z80-z80pack/README.md) | z80pack's cpmsim: Z80, 64KB, a 4MB disk image. The default | The regression suite runs here |
| [`z80-tkboard`](docs/z80-tkboard/README.md) | A homebrew Z80 board: 32KB ROM, 32KB RAM, SD card, FT245 USB serial | Works on the real board; the suite runs on [tzemu](docs/tzemu.md), our own emulator |
| [`esp32-wroom-32e`](docs/esp32-wroom-32e/README.md) | The first ESP32: 4MB flash with a FAT16 disk in it, WiFi | Works on the real board; the suite runs on Espressif's QEMU (no WiFi there) |
| [`esp32-s3`](docs/esp32-s3/README.md) | ESP32-S3: two cores, 8MB flash, WiFi | Works on the real board; the suite runs on Espressif's QEMU (one core and no WiFi there) |
| [`m68k-mega`](docs/m68k-mega/README.md) | A bare MC68000 with 1MB of SRAM and an Arduino Mega2560 on its bus, SD card | Works on the real board; the suite runs on `m68ksim` |
| [`x86-ia16`](docs/x86-ia16/README.md) | PC with a BIOS and an 8088 or later, 16-bit real mode, floppy | Ran on a ThinkPad R40 with the earlier kernel, built with ia16-gcc. Today's default, built with tzcc, has run only on emulators; its own suite runs on QEMU |
| [`x86-i386-unreal`](docs/x86-i386-unreal/README.md) | PC with a BIOS, a 386 or later and 4MB, in unreal mode, floppy | Works on a Dell PowerEdge T105; its own suite runs on QEMU |
| [`rpi-pico`](docs/rpi-pico/README.md) | Raspberry Pi Pico W (RP2040), USB serial console | Works on the real board, with one process: the commands are built into the kernel, and programs on the disk do not run yet. A boot test runs on rp2040js |
| [`rv32-fpga-papiliolx6`](docs/rv32-fpga-papiliolx6/README.md) | NEORV32 RISC-V in the FPGA of a Papilio Pro, 8MB SDRAM, RAM disk | Boots to the shell on the real board; a short test runs on Verilator |
| [`avr-uno`](docs/avr-uno/README.md) | Arduino Uno / Nano. This is tizix-mcu, a separate tiny line: a shell and scripts, without the kernel, files or processes | Works on the Uno; a serial test runs against the board |

The real machines were checked when each port was made, not again for every change since. The simulators are what we run before a release.

<img src="arch/z80-tkboard/board.jpg" width="800" height="388" alt="The homebrew Z80 board, wire-wrapped, with the SD card board beside it">

## Still in development

The machines below are **still in development**. Their code is not in this tree but in the branch [`dev`](https://github.com/TK-Developer-OSS/tizix/tree/dev), and the links go there. None of them has run on its real machine yet; reports are welcome.

| ARCH | Machine | State |
|---|---|---|
| [`z80-pc8801`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/z80-pc8801/README.md) | NEC PC-8801 (Z80, floppy) | Boots to the shell on the M88 emulator, without pipes |
| [`msx`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/msx/README.md) | MSX2 (Z80, 64KB, floppy) | Boots to the shell on openMSX |
| [`z80-trs80`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/z80-trs80/README.md) | TRS-80 Model 4P (Z80, 64KB, floppy) | Boots to the shell on xtrs |
| [`z80-zxspectrum`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/z80-zxspectrum/README.md) | ZX Spectrum +3 (Z80, 128KB, floppy) | Boots to the shell on MAME |
| [`z80-amstradcpc`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/z80-amstradcpc/README.md) | Amstrad CPC 6128 (Z80, 128KB, floppy) | Boots to the shell on MAME |
| [`z80-rc2014`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/z80-rc2014/README.md) | RC2014 Zed Pro with RomWBW (Z80, Compact Flash) | Boots to the shell on MAME |
| [`z80-x1`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/z80-x1/README.md) | Sharp X1turbo (Z80, 64KB, floppy) | Boots to the shell on MAME |
| [`z80-pcw`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/z80-pcw/README.md) | Amstrad PCW8256 (Z80, 256KB, floppy) | Boots to the shell on MAME |
| [`z80-enterprise`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/z80-enterprise/README.md) | Enterprise 128 (Z80, 128KB, floppy) | Boots to the shell on MAME |
| [`z80-samcoupe`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/z80-samcoupe/README.md) | SAM Coupé (Z80, 512KB, floppy) | Boots to the shell on MAME |
| [`z80-sharpmz`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/z80-sharpmz/README.md) | Sharp MZ-700 (Z80, 64KB, cassette tape) | Boots to the shell on MAME; the disk on the tape is read-only |
| [`z80-pc6001`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/z80-pc6001/README.md) | NEC PC-6001mkII (Z80, 64KB, cassette tape) | Boots to the shell on MAME; the disk on the tape is read-only |
| [`z80-ti84plus`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/z80-ti84plus/README.md) | TI-84 Plus calculator (Z80, 96x64 LCD) | Boots to the shell on the z80e emulator |
| [`z80-gb`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/z80-gb/README.md) | Game Boy (SM83) with an MBC3 flash cartridge | Boots to the shell on MAME |
| [`m6502`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/m6502/README.md) | NES / Famicom (6502) with a cartridge of our own design | Boots to the shell on MAME; the cartridge has not been built |
| [`m68k-x68000`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/m68k-x68000/README.md) | Sharp X68000 (MC68000, 1MB, floppy) | Boots to the shell on XM6G |
| [`x86-ia16tiny`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/x86-ia16tiny/README.md) | `x86-ia16` in 64KB of RAM | Not checked since it was split off from `x86-ia16` |
| [`x86-ia16board`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/x86-ia16board/README.md) | A homebrew 8088 board | A BIOS only; not yet run on the board |
| [`rv32-qemu`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/rv32-qemu/README.md) | RISC-V RV32IM | Boots to the shell on QEMU |
| [`mcu-low`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/mcu-low/README.md) | PIC12F683 class (tizix-mcu-low, smaller still) | Link test only; never run on a chip |

## Commands

The commands come in three packages, `MINIMAL`, `CORE` (what GNU coreutils has) and `NET` (net-tools, bind-utils and network clients). The Makefile of each machine says which ones go on its disk, and you can choose for one build:

```sh
make ARCH=z80-tkboard PACKAGES="MINIMAL CORE"
```

`z80-z80pack`, `z80-tkboard` and `esp32-wroom-32e` have all of them, except those that need hardware or a network stack the machine lacks. The others have `MINIMAL` and the first part of `CORE`, and `NET` where there is a link. `rpi-pico` and `avr-uno` have only the few that are built in. [docs/commands.md](docs/commands.md) says what each command does, and [docs/packages.md](docs/packages.md) lists the packages.

## Building

**[Building the released machines](https://tk-developer-oss.github.io/tizix/docs/building.html) has the steps for each machine, from getting the tools to writing the board.** This is a summary. We develop on Ubuntu 24.04. Every machine needs make, gcc for the host, python3, mtools and dosfstools.

| ARCH | To build | To run in a simulator |
|---|---|---|
| `z80-z80pack` | [SDCC](https://sdcc.sourceforge.net/) 4.5.0 | `cpmsim` and `receive` from [z80pack](https://github.com/udo-munk/z80pack) 1.37 |
| `z80-tkboard` | SDCC 4.5.0 | [tzemu](docs/tzemu.md), our own emulator |
| `esp32-wroom-32e` | Espressif's `xtensa-esp32-elf-gcc` and `esptool`. WiFi also needs Espressif's WiFi binaries and lwIP 2.2.0; without them it builds without WiFi | Espressif's QEMU, `qemu-system-xtensa` |
| `esp32-s3` | The same with `xtensa-esp32s3-elf-gcc` | The same QEMU |
| `m68k-mega` | m68k-elf binutils 2.30 and gcc 8.3.0. avr-gcc and avrdude for the Mega | `m68ksim`, built from [rocket68](https://github.com/habedi/rocket68), which goes in `arch/m68k-mega/rocket68/`. `make ARCH=m68k-mega` stops without it |
| `x86-ia16`, `x86-i386-unreal` | ia16-elf-gcc 6.3.0 with binutils | `qemu-system-i386` |
| `rpi-pico` | `arm-none-eabi-gcc` with newlib, CMake and the [Pico SDK](https://github.com/raspberrypi/pico-sdk) with its submodules (`PICO_SDK_PATH`) | rp2040js, for the boot test only |
| `rv32-fpga-papiliolx6` | `riscv64-unknown-elf-gcc`. For the bitstream: [NEORV32](https://github.com/stnolting/neorv32), GHDL and ISE 14.7 | GHDL and Verilator, with NEORV32 |
| `avr-uno` | avr-gcc and avr-libc; avrdude to write it | none in this repository |

z80pack, rocket68, NEORV32, QEMU, the Pico SDK and the WiFi binaries are not in this repository. `./configure` is for the Z80 machines: it looks for the tools, says what is missing, and writes only `config.mk`. Run `autoconf` first to create it. For the other machines, put the tools on `PATH` and run `make`.

```sh
git clone --branch 1.37 https://github.com/udo-munk/z80pack ../z80pack
autoconf
./configure --with-sdcc=/opt/sdcc-4.5.0/bin --with-z80pack=../z80pack
make sims                         # cpmsim and receive, put in arch/
make tzemu                        # tzemu for z80-tkboard, a git submodule (docs/tzemu.md)
make                              # z80-z80pack: kernel, commands and disk images
make ARCH=z80-tkboard             # boot.rom and sdcard.img in arch/z80-tkboard/
make ARCH=esp32-wroom-32e         # build/arch/esp32-wroom-32e/obj/flash.bin
make ARCH=esp32-s3                # build/arch/esp32-s3/obj/flash.bin
make ARCH=m68k-mega               # rom.h for the Mega's sketch, and build/arch/m68k-mega/obj/disk.img
make -C tzcc                      # the two PC ports need our compiler first
make ARCH=x86-ia16                # arch/x86-ia16/disk/floppy_tz.img
make -C arch/x86-i386-unreal -f Makefile.tz OBJ=obj/tz IMG=disk/floppy_tz.img
make ARCH=rpi-pico                # kernel.uf2 and arch/rpi-pico/sdcard.img
make ARCH=rv32-fpga-papiliolx6    # kernel.elf and disk.img in build/arch/rv32-fpga-papiliolx6/obj/
make ARCH=avr-uno                 # mcu/avr-uno/build/mcu.hex
```

## Running

```sh
make run                          # cpmsim
make ARCH=z80-tkboard run         # tzemu (Ctrl-A x to quit); run-gui opens a window
make ARCH=esp32-wroom-32e run     # QEMU (Ctrl-A x to quit); esp32-s3 is the same
make ARCH=m68k-mega run           # m68ksim (Ctrl-] to quit)
make ARCH=x86-ia16 run            # QEMU (Ctrl-] to quit)
```

For the real machines, write `boot.rom` with a ROM writer and `sdcard.img` to the whole SD card with `dd`, or `flash.bin` to the ESP32:

```sh
esptool --chip esp32 -p /dev/ttyUSB0 write-flash 0x0 build/arch/esp32-wroom-32e/obj/flash.bin
```

How the others get onto their machines (the page of each one has the details):

| ARCH | How |
|---|---|
| `esp32-s3` | `make ARCH=esp32-s3 flash PORT=/dev/ttyUSB0` |
| `m68k-mega` | Upload the sketch `arch/m68k-mega/arduino/MEGA2560_68000_DTACK_TEST` to the Mega; it carries the kernel. `dd` `disk.img` to the SD card |
| `x86-ia16`, `x86-i386-unreal` | `dd` `floppy_tz.img` to a floppy disk and boot from it |
| `rpi-pico` | Hold BOOTSEL while plugging the board in, and copy `kernel.uf2` to the drive that appears |
| `rv32-fpga-papiliolx6` | Load the bitstream, then send the kernel and the disk with `tools/upload.py` |
| `avr-uno` | `make ARCH=avr-uno flash` |

Check the device name with `lsblk` before you `dd` anything. A wrong `of=` wipes a disk.

## Testing

```sh
sh python/run_regress.sh                              # everything; parts whose tools are missing are skipped, with the reason
TIZIX_ARCH=z80-tkboard python3 python/test_core.py    # one test on one machine
```

`run_regress.sh` covers `z80-z80pack`, `z80-tkboard`, `m68k-mega` and the two ESP32s. The others have their own tests:

```sh
(cd arch/x86-ia16 && TIZIX_IMG=disk/floppy_tz.img python3 tools/test_interactive.py)          # QEMU
(cd arch/x86-i386-unreal && TIZIX_IMG=disk/floppy_tz.img python3 tools/test_interactive.py)   # QEMU
(cd arch/rpi-pico && sh tools/run_test_boot.sh)    # rp2040js; two stages fail there, see docs/rpi-pico
python3 python/test_rv32_fpga_sim.py               # Verilator; build it first with fpga/build_sim.sh
make ARCH=avr-uno test                             # the real board on /dev/ttyACM0
```

## Things to watch out for

- File names are FAT 8.3 names, and case does not matter.
- There is no memory protection.
- A command line can be 47 characters at most.
- Two commands joined by a pipe can pass at most 4KB. Three or more have no such limit.

## What's where

`src/` is the kernel all machines share, `arch/<ARCH>/` the code for one machine, `user/` the commands, `mcu/` tizix-mcu for the Arduino, `tzcc/` our own C compiler for the Z80 and the 8086, `python/` the tests, and `docs/` one page per machine and [the commands](docs/commands.md).

## Credits and license

TK is the project owner and steers the design and the real-hardware work. The code was written with Google Gemini and Anthropic Claude.

tizix uses [FatFs](https://elm-chan.org/fsw/ff/) by ChaN, and runs on [z80pack](https://github.com/udo-munk/z80pack) by Udo Munk and on tzemu, which is built on [QEMU](https://www.qemu.org/).

MIT, see [LICENSE](LICENSE). FatFs (`src/ff*`) has its own 1-clause BSD-style license.
