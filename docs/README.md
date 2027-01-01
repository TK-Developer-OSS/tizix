# tizix docs

One page per ARCH.  Each page has the same four parts: **Structure** (the parts and the memory map),
**Implementation notes** (the techniques that are not obvious, and why), **Running it** (build, run, test, cautions)
and **Open issues** (provisional points, known problems, what is not done).  The top [README](../README.md) has the
overview and the list of targets.  [Commands](commands.md) says what each command does, and
[Command packages](packages.md) which of them go on which disk.
[Building the released machines](https://tk-developer-oss.github.io/tizix/docs/building.html) has the steps from getting the tools to writing the board.

[tzemu](tzemu.md) is our own emulator: how to install it, run tizix on it, and use its network and debugger.

## Z80 and SM83

| ARCH | Target |
| --- | --- |
| [z80-z80pack](z80-z80pack/README.md) | z80pack cpmsim, the default target and the main regression suite.  Also: [tz80, the single-step Z80 debugger](z80-z80pack/tz80.md) |
| [z80-tkboard](z80-tkboard/README.md) | Homebrew Z80 board (32KB ROM, SD card, FT245 USB serial) |
| [z80-pc8801](z80-pc8801/README.md) | NEC PC-8801 on M88 |
| [msx](msx/README.md) | MSX2 on openMSX |
| [z80-trs80](z80-trs80/README.md) | TRS-80 Model 4P on xtrs |
| [z80-zxspectrum](z80-zxspectrum/README.md) | ZX Spectrum +3 on MAME |
| [z80-amstradcpc](z80-amstradcpc/README.md) | Amstrad CPC 6128 on MAME |
| [z80-rc2014](z80-rc2014/README.md) | RC2014 with RomWBW on MAME |
| [z80-x1](z80-x1/README.md) | Sharp X1turbo on MAME |
| [z80-pcw](z80-pcw/README.md) | Amstrad PCW8256 on MAME |
| [z80-enterprise](z80-enterprise/README.md) | Enterprise 128 on MAME |
| [z80-samcoupe](z80-samcoupe/README.md) | SAM Coupé on MAME |
| [z80-sharpmz](z80-sharpmz/README.md) | Sharp MZ-700 (cassette tape) on MAME |
| [z80-pc6001](z80-pc6001/README.md) | NEC PC-6001mkII (cassette tape) on MAME |
| [z80-gb](z80-gb/README.md) | Game Boy with an MBC3 cartridge on MAME |
| [z80-ti84plus](z80-ti84plus/README.md) | TI-84 Plus on z80e |

## 6502 and 68000

| ARCH | Target |
| --- | --- |
| [m6502](m6502/README.md) | NES / Famicom with a cartridge of our own design, on MAME |
| [m68k-mega](m68k-mega/README.md) | Bare MC68000 driven by an Arduino Mega2560 |
| [m68k-x68000](m68k-x68000/README.md) | Sharp X68000 on XM6G |

## x86

| ARCH | Target |
| --- | --- |
| [x86-ia16](x86-ia16/README.md) | 16-bit real mode, 8088 and later, QEMU and real PCs |
| [x86-ia16tiny](x86-ia16tiny/README.md) | 16-bit real mode in 64KB |
| [x86-ia16board](x86-ia16board/README.md) | BIOS for a homebrew 8088 board |
| [x86-i386-unreal](x86-i386-unreal/README.md) | 386 and later in unreal mode |

## Microcontrollers and RISC-V

| ARCH | Target |
| --- | --- |
| [esp32-wroom-32e](esp32-wroom-32e/README.md) | ESP32, bare metal.  Also: [the MCP server (mcpd)](esp32-wroom-32e/mcp.md), [/dev/rgb](esp32-wroom-32e/dev-rgb.md) |
| [esp32-s3](esp32-s3/README.md) | ESP32-S3, bare metal, on the real board and Espressif's QEMU |
| [rpi-pico](rpi-pico/README.md) | Raspberry Pi Pico W |
| [rv32-qemu](rv32-qemu/README.md) | RISC-V RV32IM on QEMU |
| [rv32-fpga-papiliolx6](rv32-fpga-papiliolx6/README.md) | NEORV32 RISC-V on the Papilio Pro FPGA |
| [avr-uno](avr-uno/README.md) | Arduino Uno / Nano (tizix-mcu) |
| [mcu-low](mcu-low/README.md) | PIC12F683 class (tizix-mcu-low) |
