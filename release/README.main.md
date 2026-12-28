# tizix

A small preemptive multitasking OS, written from scratch, for machines without an MMU. It is UNIX-like: a shell with pipes and background jobs, a FAT file system, `/dev`, and a real `vi`. On the Z80 it runs in 32KB of RAM. Inspired by [FUZIX](https://github.com/EtchedPixels/FUZIX), coded by AI.

This is the **release** tree. It holds the three machines below. The many other ports (68000, 6502, x86, RISC-V, Game Boy and more) are in the development tree, the branch `dev`.

| ARCH | Machine | How it is checked |
|---|---|---|
| [`z80-z80pack`](docs/z80-z80pack/README.md) | z80pack's cpmsim: Z80, 64KB, a 4MB disk image. The default | The regression suite runs here |
| [`z80-tkboard`](docs/z80-tkboard/README.md) | A homebrew Z80 board: 32KB ROM, 32KB RAM, SD card, FT245 USB serial | Works on the real board; the suite runs on `z80boardsim` |
| [`esp32-wroom-32e`](docs/esp32-wroom-32e/README.md) | The first ESP32: 4MB flash with a FAT16 disk in it, WiFi | Works on the real board; the suite runs on Espressif's QEMU (no WiFi there) |

<img src="arch/z80-tkboard/board.jpg" width="800" height="388" alt="The homebrew Z80 board, wire-wrapped, with the SD card board beside it">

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
| `z80-z80pack` | [SDCC](https://sdcc.sourceforge.net/) 4.5.0 | `cpmsim` and `receive` from the tizix fork of z80pack |
| `z80-tkboard` | SDCC 4.5.0 | `z80boardsim` from the same fork |
| `esp32-wroom-32e` | Espressif's `xtensa-esp32-elf-gcc` and `esptool`. WiFi also needs Espressif's WiFi binaries and lwIP 2.2.0; without them it builds without WiFi | Espressif's QEMU, `qemu-system-xtensa` |

The simulators and the WiFi binaries are not in this repository. `./configure` looks for the Z80 tools, says what is missing, and writes only `config.mk`. Run `autoconf` first to create it.

```sh
autoconf
./configure --with-sdcc=/opt/sdcc-4.5.0/bin --with-z80pack=../z80pack-tizix
make sims                         # cpmsim, receive and z80boardsim, copied into arch/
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

tizix uses [FatFs](https://elm-chan.org/fsw/ff/) by ChaN, and its Z80 simulators are forked from [z80pack](https://github.com/udo-munk/z80pack) by Udo Munk.

MIT, see [LICENSE](LICENSE). FatFs (`src/ff*`) has its own 1-clause BSD-style license.
