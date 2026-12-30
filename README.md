# tizix

A small preemptive multitasking OS, written from scratch, for machines without an MMU. It is UNIX-like: a shell with pipes and background jobs, a FAT file system, `/dev`, and a real `vi`. On the Z80 it runs in 32KB of RAM. Inspired by [FUZIX](https://github.com/EtchedPixels/FUZIX), coded by AI.

This is the branch `main`, the official release. It holds three machines. 27 more are [still in development](#still-in-development), in the branch `dev`.

## Released

| ARCH | Machine | How it is checked |
|---|---|---|
| [`z80-z80pack`](docs/z80-z80pack/README.md) | z80pack's cpmsim: Z80, 64KB, a 4MB disk image. The default | The regression suite runs here |
| [`z80-tkboard`](docs/z80-tkboard/README.md) | A homebrew Z80 board: 32KB ROM, 32KB RAM, SD card, FT245 USB serial | Works on the real board; the suite runs on `z80boardsim` |
| [`esp32-wroom-32e`](docs/esp32-wroom-32e/README.md) | The first ESP32: 4MB flash with a FAT16 disk in it, WiFi | Works on the real board; the suite runs on Espressif's QEMU (no WiFi there) |

<img src="arch/z80-tkboard/board.jpg" width="800" height="388" alt="The homebrew Z80 board, wire-wrapped, with the SD card board beside it">

## Still in development

The machines below are **still in development**. Their code is not in this tree but in the branch [`dev`](https://github.com/TK-Developer-OSS/tizix/tree/dev), and the links go there. Where only an emulator is named, nobody has tried the real machine yet; reports are welcome.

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
| [`m68k-mega`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/m68k-mega/README.md) | A bare MC68000 with an Arduino Mega2560 on its bus | Works on the real board |
| [`m68k-x68000`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/m68k-x68000/README.md) | Sharp X68000 (MC68000, 1MB, floppy) | Boots to the shell on XM6G |
| [`x86-ia16`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/x86-ia16/README.md) | PC with an 8088 or later, 16-bit real mode | Works on QEMU and on a ThinkPad R40 |
| [`x86-ia16tiny`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/x86-ia16tiny/README.md) | The same in 64KB of RAM | Not checked since it was split off from `x86-ia16` |
| [`x86-ia16board`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/x86-ia16board/README.md) | A homebrew 8088 board | A BIOS only; not yet run on the board |
| [`x86-i386-unreal`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/x86-i386-unreal/README.md) | PC with a 386 or later and 4MB, in unreal mode | Works on QEMU and on a Dell PowerEdge T105 |
| [`esp32-s3`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/esp32-s3/README.md) | ESP32-S3 (two cores, 8MB flash, WiFi) | Works on the real board |
| [`rpi-pico`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/rpi-pico/README.md) | Raspberry Pi Pico W (RP2040) | Works on the real board |
| [`rv32-qemu`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/rv32-qemu/README.md) | RISC-V RV32IM | Boots to the shell on QEMU |
| [`rv32-fpga-papiliolx6`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/rv32-fpga-papiliolx6/README.md) | NEORV32 RISC-V on the Papilio Pro FPGA | Boots on the real board |
| [`avr-uno`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/avr-uno/README.md) | Arduino Uno / Nano (tizix-mcu, a separate tiny line without the kernel) | Runs on the Uno |
| [`mcu-low`](https://github.com/TK-Developer-OSS/tizix/blob/dev/docs/mcu-low/README.md) | PIC12F683 class (tizix-mcu-low, smaller still) | Link test only; never run on a chip |

## Commands

The commands come in three packages, `MINIMAL`, `CORE` (what GNU coreutils has) and `NET` (net-tools, bind-utils and network clients). The Makefile of each machine says which ones go on its disk, and you can choose for one build:

```sh
make ARCH=z80-tkboard PACKAGES="MINIMAL CORE"
```

All three machines have all of them, except those that need hardware or a network stack the machine lacks. [docs/commands.md](docs/commands.md) says what each command does, and [docs/packages.md](docs/packages.md) lists the packages.

## Building

We develop on Ubuntu 24.04. Every machine needs make, gcc for the host, python3, mtools and dosfstools.

| ARCH | To build | To run in a simulator |
|---|---|---|
| `z80-z80pack` | [SDCC](https://sdcc.sourceforge.net/) 4.5.0 | `cpmsim` and `receive` from [z80pack](https://github.com/udo-munk/z80pack) 1.37 |
| `z80-tkboard` | SDCC 4.5.0 | `z80boardsim`, built from `arch/z80-tkboard/sim/` and the Z80 core of z80pack 1.37 |
| `esp32-wroom-32e` | Espressif's `xtensa-esp32-elf-gcc` and `esptool`. WiFi also needs Espressif's WiFi binaries and lwIP 2.2.0; without them it builds without WiFi | Espressif's QEMU, `qemu-system-xtensa` |

z80pack, QEMU and the WiFi binaries are not in this repository. `./configure` looks for the Z80 tools, says what is missing, and writes only `config.mk`. Run `autoconf` first to create it.

```sh
git clone --branch 1.37 https://github.com/udo-munk/z80pack ../z80pack
autoconf
./configure --with-sdcc=/opt/sdcc-4.5.0/bin --with-z80pack=../z80pack
make sims                         # cpmsim, receive and z80boardsim, put in arch/
make                              # z80-z80pack: kernel, commands and disk images
make ARCH=z80-tkboard             # boot.rom and sdcard.img in arch/z80-tkboard/
make ARCH=esp32-wroom-32e         # build/arch/esp32-wroom-32e/obj/flash.bin
```

## Running

```sh
make run                          # cpmsim
make ARCH=z80-tkboard run         # z80boardsim
make ARCH=esp32-wroom-32e run     # QEMU (Ctrl-A x to quit)
```

For the real machines, write `boot.rom` with a ROM writer and `sdcard.img` to the whole SD card with `dd`, or `flash.bin` to the ESP32:

```sh
esptool --chip esp32 -p /dev/ttyUSB0 write-flash 0x0 build/arch/esp32-wroom-32e/obj/flash.bin
```

Check the device name with `lsblk` before you `dd` anything. A wrong `of=` wipes a disk.

## Testing

```sh
sh python/run_regress.sh                              # everything; parts whose tools are missing are skipped, with the reason
TIZIX_ARCH=z80-tkboard python3 python/test_core.py    # one test on one machine
```

## Things to watch out for

- File names are FAT 8.3 names, and case does not matter.
- There is no memory protection.
- A command line can be 47 characters at most.
- Two commands joined by a pipe can pass at most 4KB. Three or more have no such limit.

## What's where

`src/` is the kernel all machines share, `arch/<ARCH>/` the code for one machine, `user/` the commands, `tzcc/` our own C compiler for the Z80, `python/` the tests, and `docs/` one page per machine and [the commands](docs/commands.md).

## Credits and license

TK is the project owner and steers the design and the real-hardware work. The code was written with Google Gemini and Anthropic Claude.

tizix uses [FatFs](https://elm-chan.org/fsw/ff/) by ChaN, runs on [z80pack](https://github.com/udo-munk/z80pack) by Udo Munk, and its board simulator (`arch/z80-tkboard/sim/`) is based on z80pack.

MIT, see [LICENSE](LICENSE). FatFs (`src/ff*`) has its own 1-clause BSD-style license.
