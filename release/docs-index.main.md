# tizix docs

One page per ARCH: **Structure**, **Implementation notes**, **Running it** and **Open issues**.
The pages are shared with the development tree, so some of them mention machines that are only there.

| Page | What it is about |
| --- | --- |
| [z80-z80pack](z80-z80pack/README.md) | z80pack's cpmsim, the default target.  Also: [tz80, the single-step Z80 debugger](z80-z80pack/tz80.md) |
| [z80-tkboard](z80-tkboard/README.md) | Homebrew Z80 board (32KB ROM, SD card, FT245 USB serial) |
| [esp32-wroom-32e](esp32-wroom-32e/README.md) | ESP32, bare metal.  Also: [the MCP server (mcpd)](esp32-wroom-32e/mcp.md), [/dev/rgb](esp32-wroom-32e/dev-rgb.md) |
| [esp32-s3](esp32-s3/README.md) | ESP32-S3: what differs from the ESP32 |
| [m68k-mega](m68k-mega/README.md) | Bare MC68000 driven by an Arduino Mega2560 |
| [x86-ia16](x86-ia16/README.md) | PC in 16-bit real mode, 8088 and later |
| [x86-i386-unreal](x86-i386-unreal/README.md) | PC in unreal mode, 386 and later |
| [rpi-pico](rpi-pico/README.md) | Raspberry Pi Pico W |
| [rv32-fpga-papiliolx6](rv32-fpga-papiliolx6/README.md) | NEORV32 RISC-V on the Papilio Pro FPGA |
| [avr-uno](avr-uno/README.md) | Arduino Uno / Nano (tizix-mcu) |
| [Building the released machines](https://tk-developer-oss.github.io/tizix/docs/building.html) | How to get the tools and build each one, step by step |
| [Commands](commands.md) | What each command does, with its options and limits |
| [Command packages](packages.md) | Which commands go on which disk, and how to choose |
