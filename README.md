# tizix

A scratch-built, preemptive multitasking OS for Z80 and beyond (8-bit & 16-bit retro CPUs), engineered to thrive in just 32KB of RAM. Inspired by FUZIX, coded by AI.

It's a tiny UNIX-like OS for CPUs without an MMU. It runs on the Z80, the 6502, the 68000, the ESP32 and the Raspberry Pi Pico W — in simulators, and on real boards too.

**The star of the show: a real `vi`, running right on the machine.** A full-screen, modal editor (80×24) with insert and command modes, counted `dd` / `yy` and put, undo, and `:w` / `:q` / `:q!` / `:wq` / `:x`. On the Z80 it's compiled with our own C compiler and squeezed into just 12KB — three 4KB blocks — using overlays. Edit your files on an 8-bit machine, no host PC needed.

```
[/root]# ls /
bin/
root/
etc/
var/
dev/
[/root]# cat /etc/rc | wc -l
3
[/root]# a &
[/root]# ps
BLK ST CMD ARGS
0 rdy (init)
2 run sh
5 rdy a
```
(`a` is a little test program that keeps printing `A` in the background. We left its output out.)

## Why tizix exists

It started with a homebrew Z80 board. Moved by the romance of [FUZIX](https://github.com/EtchedPixels/FUZIX), I was wire-wrapping one together from what little information I could find: a Toshiba Z80 at 8MHz, a 32KB EEPROM in a ZIF socket, 32KB of SRAM, an FT245 USB serial module and an SD card on a second board.

<img src="arch/z80-tkboard/board.jpg" width="800" height="388" alt="The homebrew Z80 board, wire-wrapped: the Z80, the 32KB EEPROM in a ZIF socket, the SRAM on an adapter and the FT245 module, with the SD card board beside it">

I had already written the first boot loader (stage 1 and stage 1.5) and the SD card reader by hand, with [FatFs](http://elm-chan.org/fsw/ff/) on top for the file system, and the board was ready for a real system. Then, just as it came time to make the ROM, I found that FUZIX would not fit. It is made for machines with far more than 64KB of RAM and bank switching (z80pack's cpmsim gives it 512KB), and my board had 32KB of ROM and 32KB of RAM. I had built the whole board without reading the docs properly. Entirely my own fault. That hit hard.

So I started thinking about how to do it in 32KB, and that turned into "I'll build it myself." The first code of the system itself came from Google's AI Mode (Gemini) in its early days, asked through the web chat, and that went into stage 2 on the SD card. Getting commands to run anywhere in memory through the IY register, and squeezing a real `vi` into 12KB, took the longest. AI wrote much of the code, but I forgot to eat and sleep giving it directions.

The need was right there.

That board is `z80-tkboard` in the table below, and it is still on my desk. The board that was too small for FUZIX now boots a preemptive multitasking UNIX of its own from that 32KB ROM: a shell with pipes, jobs in the background, and `vi` editing files on the SD card, all in 32KB of RAM. Everything else here, the other CPUs and machines, our own C compiler, the AI-driven workflow, grew out of that one board.

## What it does

- **Real multitasking.** A timer interrupt switches between processes. Run things in the background with `cmd &`, check them with `ps`, stop them with `kill`, and hit Ctrl+C to stop whatever's in the foreground.
- **A proper shell.** `/bin/sh` is just a normal process that init starts. You get pipes (`A | B`, backed by a 4KB buffer in the kernel), `>` / `<` redirection, quoting, history with the arrow keys (saved in `/root/history`), and `cd` / `pwd`. It runs `/etc/rc` when it starts.
- **Files.** FAT (via FatFs) with a small VFS on top, plus a `/dev` with `null`, `fda` and `fdb`. You can read and write the raw disks with `dd`.
- **Commands.** About a hundred of them in `/bin`: a good part of GNU coreutils (`ls cp sort cut tr od md5sum expr` ...), `grep`, `sed`, `vi`, and network tools (`dig host ifconfig netstat telnet`). [docs/commands.md](docs/commands.md) says what each one does. `vi` squeezes into three 4KB blocks thanks to overlays. `rx` pulls files in over XMODEM — handy for updating a board's SD card without pulling it out.
- **Networking** (`z80-z80pack`, `z80-tkboard`). Start the `net &` daemon and `telnet`, `tzftp`, `dig` and `host` can talk to TCP hosts: through a modem that `make run` sets up on the PC, or through an ESP-WROOM-02 on the board (tzemu has one built in).
- **Command packages.** `arch/packages.mk` sorts the commands into `MINIMAL`, `CORE` (what GNU coreutils has) and `NET` (net-tools, bind-utils and the network clients), and each machine's Makefile picks what fits on its disk. See [docs/packages.md](docs/packages.md).
- **ESP32** (`esp32-wroom-32e`, `esp32-s3`). A single ESP32 runs the same kernel and commands off its own flash: built-in WiFi (DHCP, TCP, TLS, NTP), an MCP server (`mcpd`, so an AI client such as Claude Code can drive the board; see [docs/esp32-wroom-32e/mcp.md](docs/esp32-wroom-32e/mcp.md)), pins under `/dev/gpio/N` as on the Pico and the mcu/ ports (`echo 1 > /dev/gpio/4`, `ls /dev/gpio`), the board's RGB LED as `/dev/rgb` (`echo 0 255 0 > /dev/rgb`; a WS2812 needs sub-microsecond pulses, so the `esp32d` helper daemon makes them behind the node; see [docs/esp32-wroom-32e/dev-rgb.md](docs/esp32-wroom-32e/dev-rgb.md)), and, for now, commands for the other peripherals (I2C, SPI, ADC, PWM) through `esp32d`. Both chips have two cores: `tzsh -b FILE` keeps a shell script running on the second core, apart from the shell's own `&` jobs. The example scripts are in `/root/tzsh`; `tzsh /root/tzsh/rgb.sh cyan` drives `/dev/rgb` from a script.

## Where it runs

### Released

These ten are the official release: the default target, and every machine that has run on real hardware. They are also in the branch [`main`](https://github.com/TK-Developer-OSS/tizix/tree/main), which holds nothing else.

| ARCH | Target | Status |
|---|---|---|
| [`z80-z80pack`](docs/z80-z80pack/README.md) | z80pack's cpmsim (Z80, 64KB, a 4MB disk image) | The default. The regression suite runs here |
| [`z80-tkboard`](docs/z80-tkboard/README.md) | A homebrew Z80 board (32KB ROM + SD card, FT245 USB serial) | Works on the real board. The regression suite also runs on [tzemu](docs/tzemu.md), our own emulator |
| [`esp32-wroom-32e`](docs/esp32-wroom-32e/README.md) | A single ESP32 (ESP32-WROOM-32E, Xtensa LX6, 4MB flash with a FAT16 disk in it) | Boots on the real board: shell, FAT, WiFi, MCP server, GPIO and friends. The regression suite runs on Espressif's QEMU (WiFi is real-hardware only) |
| [`m68k-mega`](docs/m68k-mega/README.md) | A bare MC68000 with an Arduino Mega2560 driving its bus (1MB SRAM, SD card) | Works on the real board (shell, pipes, background jobs, XMODEM). Simulator: m68ksim |
| [`x86-ia16`](docs/x86-ia16/README.md) | 16-bit real-mode x86 (8088 or later; PC BIOS), QEMU and real hardware (CGA/VGA text screen + PC/XT or PS/2 keyboard; COM1 too if the machine has one) | Boots from a floppy, a hard disk or an SD card (BIOS INT 13h). The shell, `vi`, pipes and background jobs work. Process slots and 4KB memory blocks are sized from the memory found at boot. Tried on a ThinkPad R40 (USB floppy; that was the earlier kernel built with ia16-gcc, and today's default, built with tzcc, has run only on emulators), and on an IBM PC 5150 (8088, 256KB, CGA, 360KB floppy) emulated by PCjs in the browser. The regression suite runs on QEMU (floppy and IDE-disk boot) |
| [`x86-i386-unreal`](docs/x86-i386-unreal/README.md) | x86 PCs with a 386 or later and 4MB of memory or more, in unreal mode (real mode that can reach all 4GB; see [the section below](#about-the-x86-i386-unreal-port-unreal-mode)). QEMU and real hardware | Grew out of `x86-ia16`. The kernel's C is compiled by tzcc. Boots from a floppy; the shell, `vi`, pipes, XMODEM, an interrupt-driven serial driver, networking through an RS-232C modem (including `telnetd` for dial-in) and updating itself over the serial line work. Tried on a Dell PowerEdge T105 (USB floppy, 2GB). The regression suite runs on QEMU (128MB) and, over a serial cable, on the real machine |
| [`esp32-s3`](docs/esp32-s3/README.md) | ESP32-S3 (dual Xtensa LX7, 512KB SRAM, 8MB flash) | Boots on the real board with the same kernel and commands as `esp32-wroom-32e`: shell, FAT, WiFi, MCP server, `/dev/gpio/N`, `/dev/rgb` and the `esp32d` peripherals. The second core runs scripts started with `tzsh -b FILE`, while the first keeps the kernel, the shell and WiFi. The regression suite runs on Espressif's QEMU (no second core and no WiFi there) |
| [`rpi-pico`](docs/rpi-pico/README.md) | Raspberry Pi Pico W (RP2040, dual Cortex-M0+, 264KB SRAM) with an optional SD card on SPI0 | Works on the real board: boots to the shell over the USB serial console. One process only for now: the commands are built into the kernel, and programs on the disk do not run yet. The root is the FAT SD card if one is present, otherwise a 1MB writable FAT in the Pico's own flash, so no SD card is required; `/dev/gpio/N` drives the pins (`echo 1 > /dev/gpio/5`, `cat /dev/gpio/5`, `ls /dev/gpio`), the same form as the mcu/ ports. Core 0 handles the hardware and the Wi-Fi chip, core 1 runs tizix. Only the original Pico W (RP2040) has been tried so far; more boards in the Pico family are planned. No simulator, no regression suite yet |
| [`rv32-fpga-papiliolx6`](docs/rv32-fpga-papiliolx6/README.md) | A NEORV32 RISC-V core in the Papilio Pro's Spartan-6 FPGA (8MB SDRAM, UART console, RAM disk) | Boots on the real board through the UART loader at 64MHz |
| [`avr-uno`](docs/avr-uno/README.md) | Arduino Uno / Nano (ATmega328P, 32KB flash, 2KB RAM) | tizix-mcu, a separate tiny line (`mcu/`): no kernel, file system or processes. Runs on the Uno |

### Still in development

These are only in this branch, `dev`. They work as far as the status says, and may change.

| ARCH | Target | Status |
|---|---|---|
| [`z80-pc8801`](docs/z80-pc8801/README.md) | NEC PC-8801 (Z80, 5.25" floppy, text VRAM console) on the M88 emulator | Boots to the shell with the FAT disk, `vi` and the usual commands. Pipes are stubbed out for now (the kernel code area is tight). Not tried on real hardware. The regression suite (23 tests) runs on M88 under Wine |
| [`m68k-x68000`](docs/m68k-x68000/README.md) | Sharp X68000 (MC68000, 1MB RAM minimum, 2HD floppy) on XM6G with a real IPL-ROM | Boots from a 2HD floppy image to the shell: FAT12 read/write, `vi`, pipes, background jobs and `kill`. Console and disk go through the ROM's IOCS, so no X68000 hardware is programmed directly. Not tried on real hardware yet. The regression suite (27 tests) runs on XM6G under Wine and reads the console from the emulator's memory |
| [`msx`](docs/msx/README.md) | MSX2 (Z80, 64KB RAM, 3.5" 2DD floppy with the machine's own disk ROM, 80-column text screen) on openMSX | Boots to the shell: FAT12 read/write, `vi`, `date` (the clock is set from the RP-5C01 at boot), pipes and background jobs. A 128KB-VRAM machine gets a sector cache in the spare VRAM, which is what keeps typing from dropping keys (see [the section below](#about-the-msx-port)). Not tried on real hardware yet |
| [`z80-trs80`](docs/z80-trs80/README.md) | TRS-80 Model 4P (Z80 4MHz, 64KB RAM, floppy, 80x24 memory-mapped text screen) on xtrs | Boots to the shell on the emulator: FAT12 read/write on the WD1793 floppy controller, pipes, the screen and keyboard, and a serial port that works as a second console (that is what the regression test drives). Not tried on real hardware yet |
| [`z80-zxspectrum`](docs/z80-zxspectrum/README.md) | ZX Spectrum +3 (Z80 3.5MHz, 128KB RAM used as all-RAM, 3" floppy, 32x24 text on the bitmap screen) on MAME | Boots to the shell on the emulator: FAT12 read/write on the uPD765 floppy controller, pipes, `vi`, the screen and the keyboard matrix. The regression test (`python/test_z80_zxspectrum.py`) types into the emulated keyboard and reads the screen as text. Not tried on real hardware yet |
| [`z80-amstradcpc`](docs/z80-amstradcpc/README.md) | Amstrad CPC 6128 (Z80 4MHz, 128KB RAM, 3" floppy, 80x25 text on the mode 2 screen) on MAME | Boots to the shell on the emulator (`|CPM` at the BASIC prompt): FAT12 read/write on the uPD765 floppy controller, pipes, the screen and the keyboard matrix. The regression test (`python/test_z80_amstradcpc.py`) types through MAME's natural keyboard and reads the screen as text. Not tried on real hardware yet |
| [`z80-rc2014`](docs/z80-rc2014/README.md) | RC2014 Zed Pro (Z80 7.3728MHz, 512K RAM / 512K flash with RomWBW, SIO/2 serial, Compact Flash) on MAME | Boots from the CF card through RomWBW to the shell on a serial terminal: FAT12 read/write on the card, pipes, `vi`, background jobs. The regression test (`python/test_z80_rc2014.py`) talks to SIO/2 channel A through a socket. Not tried on real hardware yet |
| [`z80-x1`](docs/z80-x1/README.md) | Sharp X1turbo (Z80 4MHz, 64KB RAM, 2D floppy, 40x25 text) on MAME | Boots to the shell on the emulator: FAT12 read/write on the MB8877 floppy controller, pipes, `vi`. The regression test (`python/test_z80_x1.py`) passes 8/8. Uses our own stand-in ROMs (no manufacturer code). Not tried on real hardware; whether it is fast enough for real use is not known |
| [`z80-pcw`](docs/z80-pcw/README.md) | Amstrad PCW8256 (Z80 3.4MHz, 256KB RAM, 3" floppy, 90x32 text on the bitmap screen) on MAME | Boots to the shell on the emulator: FAT12 read/write on the uPD765, pipes, `vi`. The regression test (`python/test_z80_pcw.py`) passes 8/8, and typing in a MAME window was checked by hand. Uses our own stand-in ROMs (no manufacturer code). Not tried on real hardware; whether it is fast enough for real use is not known |
| [`z80-enterprise`](docs/z80-enterprise/README.md) | Enterprise 128 (Z80 4MHz, 128KB RAM, EXDOS floppy, 80x25 text) on MAME | Boots to the shell on the emulator: FAT12 read/write on the WD1770, pipes, `vi`. The regression test (`python/test_z80_enterprise.py`) passes 8/8. Uses our own stand-in ROMs (no manufacturer code). Not tried on real hardware; whether it is fast enough for real use is not known |
| [`z80-samcoupe`](docs/z80-samcoupe/README.md) | SAM Coupé (Z80 6MHz, 512KB RAM, 3.5" floppy, 64x24 text on the mode 3 screen) on MAME | Boots to the shell on the emulator: FAT12 read/write on the WD1772, pipes, `vi`. The regression test (`python/test_z80_samcoupe.py`) passes 8/8, and typing in a MAME window was checked by hand. Uses our own stand-in ROMs (no manufacturer code). Not tried on real hardware; whether it is fast enough for real use is not known |
| [`z80-sharpmz`](docs/z80-sharpmz/README.md) | Sharp MZ-700 (Z80 3.5MHz, 64KB RAM, cassette tape, 40x25 text) on MAME | Boots from tape to the shell on the emulator: a read-only FAT volume on the tape (it seeks forward and asks for a rewind), pipes. The regression test (`python/test_z80_sharpmz.py`) passes 8/8. F1 gives ESC (the MZ-700 has no ESC key). Uses our own stand-in ROMs (no manufacturer code). Not tried on real hardware; whether it is fast enough for real use is not known |
| [`z80-pc6001`](docs/z80-pc6001/README.md) | NEC PC-6001mkII (Z80 4MHz, 64KB RAM, cassette tape, 32x16 text) on MAME | Boots from tape to the shell on the emulator: a read-only FAT volume on the tape, pipes. The regression test (`python/test_z80_pc6001.py`) passes 8/8. There is no loader for a real machine yet. Uses our own stand-in ROMs (no manufacturer code). Not tried on real hardware; whether it is fast enough for real use is not known |
| [`z80-gb`](docs/z80-gb/README.md) | Nintendo Game Boy (Sharp SM83 4.19MHz, 8KB work RAM, no keyboard) with an MBC3 cartridge: 2MB flash, 32KB battery-backed SRAM, a real-time clock (the MouseBiteLabs MBC3 Type A board) on MAME | Boots to the shell on the emulator: a 20x18 text screen and a soft keyboard on the pad, FAT12 read/write on the cartridge flash itself, pipes, background jobs, `vi` (it saves), `hwclock` / `date` from the MBC3 clock. The commands run straight from ROM banks; four processes, one 8KB SRAM bank each. The regression test (`python/test_z80_gb.py`) presses the pad from a Lua script and reads what the console was given. Not tried on real hardware yet |
| [`m6502`](docs/m6502/README.md) | Nintendo NES / Famicom (Ricoh 2A03, a 6502 at 1.79MHz, 2KB RAM, no keyboard) with a cartridge of our own design: 32KB PRG ROM, 32KB CHR ROM, 32KB SRAM in 8KB banks, an SD card; on MAME | Boots to the shell on the emulator: 30x28 text and the Game Boy port's soft keyboard on the pad, FAT read/write on the SD card, pipes (through a file), `vi` (it saves) and 32 commands. FatFs runs from the CHR ROM as overlays (see [the section below](#about-the-m6502-port-nes--famicom)). `make ARCH=m6502 selftest` and `tools/run.py --headless` test it on MAME. Not tried on real hardware: the cartridge has not been built yet |
| [`z80-ti84plus`](docs/z80-ti84plus/README.md) | Texas Instruments TI-84 Plus (Z80, 1MB flash, 96x64 LCD as 16x8 text, the link port as the console) on the z80e emulator | Boots to the shell on the emulator through our small frontend `tools/tizsim`. Never run on a real calculator |
| [`x86-ia16tiny`](docs/x86-ia16tiny/README.md) | 16-bit real-mode x86 with only 64KB of RAM (8088 or later; PC BIOS, FAT12 floppy) | A copy of `x86-ia16` squeezed to 64KB, split off when `x86-ia16` moved to a 128KB floor. Not checked since the split |
| [`x86-ia16board`](docs/x86-ia16board/README.md) | A homebrew 8088 board (OKI 80C88, SRAM, FT245RL USB serial console, Compact Flash) | A small BIOS of our own, meant to boot the `x86-ia16` image. Not yet run on the board |
| [`rv32-qemu`](docs/rv32-qemu/README.md) | 32-bit RISC-V (RV32IM + Zicsr, M mode) on QEMU's `riscv32 virt` (128MB RAM, NS16550 UART, RAM disk) | Boots to the shell on QEMU |
| [`mcu-low`](docs/mcu-low/README.md) | PIC12F683 class (2048 words, EEPROM) | tizix-mcu-low (`mcu-low/`), for parts with no room for a shell. Link test only; never run on a chip |

Each ARCH links to its page under [docs/](docs/README.md): how it is built, the implementation notes, how to run it, and the open issues.

**[HELP] Reports from real-machine owners wanted.**  Several ports have only run on an emulator (for example `z80-x1`, `z80-pcw`, `z80-enterprise`, `z80-samcoupe`, `z80-sharpmz`, `z80-pc6001`, `z80-amstradcpc`, `z80-zxspectrum`). Their key assignments were made from the emulator's key definitions, and some hardware details (boot, disk or tape timing, the screen) can only be checked on a real machine; each port's README lists them. If you run one on a real machine, please open an issue with what works and what does not.

### Our own emulators

From now on we make the emulators ourselves too. **[tzemu](docs/tzemu.md)** is a fork of QEMU with our machines added; it is not an official QEMU. It starts with the homebrew Z80 board (`z80-tkboard`): the CPU, the SD card, the serial console in a terminal or a window, and the WiFi module, so `net &` works without any hardware. The other ports stay on the emulators named above until tzemu has their machine.

## How it's put together

- **Hardware stuff stays out of `src/`.** The kernel core in `src/` is shared by every target, and anything hardware-specific goes in `arch/<arch>/`. Fix something once and every target gets the fix.
- **Z80 programs can run anywhere in memory.** They're position-independent code based on the IY register, so they work wherever they land in the 4KB blocks — no relocation at load time. The Z80 commands are built with **tzcc** (`tzcc/`), our own **C compiler for the Z80**, which spits out IY-relative code directly. The Z80 kernel and a few commands use SDCC. On the 68000, gcc's `-mpcrel` does the same trick, so tzcc isn't used there.
- **No memory protection** — on purpose. Big programs fit into small slots by splitting into processes, sharing memory, and using overlays.

## Try it first

### In your browser

tizix runs right here in your web browser:

**tizix on an IBM PC XT. [ https://tk-developer-oss.github.io/tizix/web/ibm-pc-xt/ ](https://tk-developer-oss.github.io/tizix/web/ibm-pc-xt/)**

- The `x86-ia16` floppy boots in [PCjs](https://www.pcjs.org) on an emulated 8088 (4.77MHz, 256KB, CGA, 360KB floppy), with the open-source [GLaBIOS](https://github.com/640-KB/GLaBIOS). No IBM ROM is used.
- It reaches the shell in about 15 seconds. Click the screen, then try `ls /bin`, `echo hello | cat`, `a &` then `ps` and `kill`, or `vi`. The arrow keys recall the shell history.
- Nothing is saved: reloading the page starts again from the original disk.
- The page is in `web/ibm-pc-xt/`.

### With Docker

Docker is all it takes, and that includes Docker Desktop on Windows. The `tizix` image has prebuilt kernels, disk images and three simulators. It doesn't include a compiler, so you can't `make` inside it. For that, see [Building](#building).

To keep your files and changes between sessions, run the container in the background with a specific name. You can safely access it using `docker exec`.

** NOTE.
This guide assumes that you already have**Docker (including Docker Desktop) installed on Windows 11**. 


**1. Start the container in the background:**
```sh
docker run -itd --name tizix tkdevelopeross/tizix:latest
```

**2. Log into the container as the `tizix` user:**
```sh
docker exec -it -u tizix tizix /bin/bash
```

**3. Manage the container lifecycle:**
```sh
docker stop tizix   # Stop the container without losing your data
docker start tizix  # Resume right where you left off
```

Once you're in as `tizix`, one command boots tizix:

| Command | What boots | To quit |
|---|---|---|
| `tizix` | z80pack (cpmsim, Z80) | Ctrl+\ |
| `tizix z80-tkboard` | the homebrew Z80 board (tzemu) | Ctrl+A, then X |
| `tizix m68k` | m68k-mega (m68ksim, 68000) | Ctrl+] |
| `tizix reset` | nothing — it puts the disk images back the way they shipped | — |

You get the shell prompt `[/root]#`. Some things to try: `ls /bin`, `echo hello | cat`, `sleep 30 &` then `ps` and `kill`, `vi memo.txt`, `cat /etc/rc`. Typing `exit` in sh won't close the simulator, because init just starts sh again, so use the quit keys above. Any files you change stay on the disk images until you run `tizix reset`. The source is in `~/tizix`, and `~/README.txt` has the same notes.


Cleanup / Uninstallation

If you want to completely remove `tizix` from your system, run the following commands:

**1. Stop and remove the container:**
```sh
docker stop tizix
docker rm tizix
```

**2. Remove the downloaded Docker image:**
```sh
docker rmi tkdevelopeross/tizix:latest
```



## Building

### What you need

We develop on Ubuntu 24.04 (the commands below assume it too).

**For every target**: make, gcc (for the host; it builds tzcc and some helpers), python3, mtools, dosfstools (`mkfs.fat`).

| ARCH | To build | To run / test in a simulator | To use real hardware |
|---|---|---|---|
| `z80-z80pack` | SDCC 4.5.0 (`sdcc`, `sdasz80`, `sdldz80`, `sdar`, `makebin`); tzcc gets built from `tzcc/` | `cpmsim` and `receive` from [z80pack](https://github.com/udo-munk/z80pack) 1.37 | — |
| `z80-tkboard` | SDCC 4.5.0 (same as above) | [tzemu](docs/tzemu.md), our own emulator (`make tzemu`) | a ROM writer (32KB kernel ROM), `dd` for the SD card image |
| `z80-pc8801` | SDCC 4.5.0 (same as above) | [M88](http://retropc.net/cisc/m88/) (a Windows PC-8801 emulator) under Wine + Xvfb, driven by `arch/z80-pc8801/tools/winerun.py`. The emulator and the PC-8801 ROM images aren't in this repo | — (not tried) |
| `msx` | SDCC 4.5.0 (same as above) | [openMSX](https://openmsx.org/) with the C-BIOS ROMs (`make ARCH=msx run`; the machine file and a stand-in disk ROM are built from `arch/msx/emu/`, no commercial ROM is needed) | a 2DD floppy drive (or a floppy emulator) for `disks/tizix.dsk` — not tried |
| `z80-trs80` | SDCC 4.5.0 (same as above) | [xtrs](http://www.tim-mann.org/xtrs.html) 4.9d (`make ARCH=z80-trs80 run`; it has the free Model 4P boot ROM built in, no commercial ROM is needed) | a Model 4P with a floppy drive (or a floppy emulator) for `disks/disk4p-0` — not tried |
| `z80-zxspectrum` | SDCC 4.5.0 (same as above) | [MAME](https://www.mamedev.org/) 0.264, `specpls3` (`make ARCH=z80-zxspectrum run`; the +3 ROMs `40092.ic7` and `40093.ic8` go on MAME's rompath, they are not in this repository) | a ZX Spectrum +3 (or a +2A with a disk drive) for `disks/disk3.dsk` — not tried |
| `z80-amstradcpc` | SDCC 4.5.0 (same as above) | [MAME](https://www.mamedev.org/) 0.264 (`cpc6128`; `make ARCH=z80-amstradcpc run`). It needs the CPC 6128 ROMs `cpc6128.rom` and `cpcados.rom` on its rompath; Amstrad allowed them to be passed on with their copyright messages kept (the BASIC in them is Locomotive Software's, whose permission is less clear); [Caprice32](https://github.com/ColinPitrat/caprice32) ships them (`rom/amsdos.rom` is `cpcados.rom`). They are not in this repository | a CPC 6128 for `disks/cpc.dsk` — not tried |
| `z80-rc2014` | SDCC 4.5.0 (same as above) | [MAME](https://www.mamedev.org/) 0.264, `rc2014zedp` with a CF module (`make ARCH=z80-rc2014 run`, needs `socat`). RomWBW 3.0.1's `RCZ80_std.rom` goes on MAME's rompath as `rc2014zedp/rcz80_std_3_0_1.rom`; RomWBW is free software, but the ROM is not in this repository | an RC2014 with RomWBW, SIO/2 and a CF module, CLOCK2 at 0.3072MHz, for `disks/cf.hd` written to a CF card — not tried |
| `z80-gb` | SDCC 4.5.0 (`sdcc -msm83`, `sdasgb`, `sdldgb`, `makebin`); tzcc builds the commands that run from ROM | [MAME](https://www.mamedev.org/) 0.264, `gameboy` (`make ARCH=z80-gb run`). MAME wants a boot ROM: our own is built (`arch/z80-gb/mbc3a/tools/bootrom.s`), not Nintendo's, so no ROM image is needed | the MouseBiteLabs MBC3 Type A cartridge (M29F160 flash) and a flash writer for `arch/z80-gb/mbc3a/tizix.gb` — not tried. A real Game Boy wants Nintendo's logo in the cartridge header; the image leaves it out unless built with `LOGO=1` |
| `m6502` | SDCC 4.5.0 (`sdcc -mmos6502`, `sdas6500`, `sdld6808`) | [MAME](https://www.mamedev.org/) 0.264, `nes` (`make ARCH=m6502 run`). MAME has no mapper like the cartridge's: `arch/m6502/nes/tools/run.lua` plays its logic and the SD card. No ROM image is needed | the cartridge (two 28C256, a 62256, 74-series logic, an SD card socket) — not built yet |
| `m68k-mega` | m68k-elf binutils + gcc 8.3.0 (`m68k-elf-gcc`, `m68k-elf-ld`, `m68k-elf-objcopy`) | `m68ksim` (built from this tree; needs rocket68, see below) | the Arduino AVR toolchain (avr-gcc, avrdude) and Windows PowerShell for `arch/m68k-mega/arduino/`, `dd` for the SD card image |
| `m68k-x68000` | m68k-elf binutils + gcc 8.3.0 (same as `m68k-mega`; this Makefile looks in `~/tools/m68k/bin`, or wherever `M68K=` points) | XM6G (XM6 Type G) under Wine + Xvfb, driven by `arch/m68k-x68000/tools/xm6run.py`. XM6G and the ROM images (`IPLROM.DAT`, `CGROM.DAT`) aren't in this repo | a 2HD floppy drive (or a floppy emulator) for the `.xdf` image |
| `esp32-wroom-32e` | Espressif's `xtensa-esp32-elf-gcc` (crosstool-NG, GCC 16.1.0) and `esptool`. For WiFi you also need Espressif's WiFi binaries and lwIP 2.2.0 (not in this repo; without them it builds without WiFi) | Espressif's QEMU, `qemu-system-xtensa -machine esp32` (`make -C arch/esp32-wroom-32e run`, Ctrl-A x to quit) | `esptool` to write `flash.bin` (4MB: kernel image at 0x1000, disk at 0x100000) to the module |
| `rpi-pico` | `arm-none-eabi-gcc`, CMake and the [Pico SDK](https://github.com/raspberrypi/pico-sdk) (point `PICO_SDK_PATH` at it). The SDK headers are needed for the commands too, not just the kernel | — (none yet) | an SD card module on SPI0 is optional (MISO GP16, CS GP17, SCK GP18, MOSI GP19); copy `kernel.uf2` onto the Pico in BOOTSEL mode, write `sdcard.img` to the card with `dd` or over XMODEM (see below) |
| `x86-ia16` | ia16-elf-gcc 6.3.0 + binutils, mtools, dosfstools | `qemu-system-i386` (`make ARCH=x86-ia16 clean all run`, Ctrl-] to quit) | a USB floppy drive (or an SD card / USB stick) to `dd` `disk/floppy.img` onto, and a BIOS-boot PC |
| `x86-i386-unreal` | ia16-elf-gcc 6.3.0 + binutils (preprocessor, assembler, linker, and the commands), tzcc (built from `tzcc/`) for the kernel, mtools, dosfstools | `qemu-system-i386 -m 128` (`arch/x86-i386-unreal/tz/check.sh` builds and boots the tzcc kernel) | a USB floppy drive to `dd` `disk/floppy_tz.img` onto and a BIOS-boot PC with a 386 or later and 4MB+. For networking: a serial cable and a Hayes-style modem (a Raspberry Pi with a USB serial adapter running `python/at_modem.py --serial` stands in for a WiFi modem); lrzsz (`sx`) for sending files by XMODEM |

Two things you'll have to get yourself — they're not in this repo:

- **[z80pack](https://github.com/udo-munk/z80pack) 1.37** (MIT), the original: `make sims` builds `cpmsim` and `receive` from it and puts them in `arch/z80-z80pack/`. Take version 1.37, not a newer one.
- **[tzemu](docs/tzemu.md)** (GPL): our own emulator, for `z80-tkboard`. It is the git submodule `tzemu/`; `make tzemu` fetches it, builds it and puts it in `arch/z80-tkboard/`.
- **[rocket68](https://github.com/habedi/rocket68)** (MIT): the 68000 CPU core inside m68ksim. Put it in `arch/m68k-mega/rocket68/`.

`./configure` checks all of this and tells you everything that's missing in one go. It only writes `config.mk` (where your tools are) and never touches the Makefiles. If you're working from a git checkout, run `autoconf` first to create `configure`.

```sh
./configure                           # look for tools on PATH
./configure --with-sdcc=/opt/sdcc-4.5.0/bin --with-m68k=/opt/m68k/bin --with-z80pack=../z80pack
make sims                             # build cpmsim and receive and put them in arch/
make tzemu                            # build tzemu (z80-tkboard) and put it in arch/
```

```sh
make                      # ARCH=z80-z80pack (default): kernel, commands and the FAT disk image
make ARCH=z80-tkboard        # the z80-tkboard ROM image
make ARCH=m68k-mega       # m68k-mega: kernel, m68ksim and the disk image
make ARCH=rpi-pico        # rpi-pico: kernel.uf2 (copied to the top of the tree) and arch/rpi-pico/sdcard.img
make -C arch/x86-i386-unreal -f Makefile.tz OBJ=obj/tz IMG=disk/floppy_tz.img   # x86-i386-unreal: tzcc kernel + commands
```

### Hint: installing the build tools

For the released machines, [Building the released machines](https://tk-developer-oss.github.io/tizix/docs/building.html) has the full steps, the ESP32's WiFi libraries included.

How we set each target up. The table above says *what* is needed; this is *how*. Paths are only examples — `./configure` takes `--with-sdcc=` / `--with-m68k=` and writes them to `config.mk`, so anywhere on disk works.

**Common (every target)**

```sh
sudo apt install build-essential python3 mtools dosfstools
```

**`z80-z80pack`, `z80-tkboard`, `z80-pc8801`: SDCC 4.5.0**

Use the official binary release, not the distro package. Ubuntu's `sdcc` is 4.2.0, whose assembler doesn't understand `.ifdef`, and the build breaks.

```sh
curl -L -o sdcc.tar.bz2 \
  https://sourceforge.net/projects/sdcc/files/sdcc-linux-amd64/4.5.0/sdcc-4.5.0-amd64-unknown-linux2.5.tar.bz2/download
sudo mkdir -p /opt/sdcc-4.5.0 && sudo tar xjf sdcc.tar.bz2 -C /opt/sdcc-4.5.0 --strip-components=1
export PATH=/opt/sdcc-4.5.0/bin:$PATH      # put it on PATH; a symlink in /usr/local/bin won't do (sdcc can't find its headers)
```

The simulator is the original z80pack: `git clone --branch 1.37 https://github.com/udo-munk/z80pack ../z80pack`, then `./configure --with-sdcc=/opt/sdcc-4.5.0/bin --with-z80pack=../z80pack` and `make sims`.

**`m68k-mega`: m68k-elf binutils 2.30 + gcc 8.3.0**

Nothing recent is packaged for this, so build it from source (the Dockerfile has the exact flags and checksums; we build it with `gcc-11` rather than Ubuntu 24.04's default gcc 13):

```sh
sudo apt install gcc-11 g++-11 bison flex texinfo libgmp-dev libmpfr-dev libmpc-dev
# binutils-2.30.tar.gz, then:
CC=gcc-11 CXX=g++-11 ../binutils-2.30/configure --target=m68k-elf --prefix=/opt/m68k --disable-nls --disable-werror
make -j"$(nproc)" && sudo make install
# gcc-8.3.0.tar.gz, then (PATH must already contain /opt/m68k/bin):
CC=gcc-11 CXX=g++-11 ../gcc-8.3.0/configure --target=m68k-elf --prefix=/opt/m68k --disable-nls --disable-threads \
    --disable-shared --disable-libssp --enable-languages=c --without-headers --with-newlib --disable-werror
make -j"$(nproc)" all-gcc all-target-libgcc && sudo make install-gcc install-target-libgcc
```

Then put [rocket68](https://github.com/habedi/rocket68) in `arch/m68k-mega/rocket68/`; `make ARCH=m68k-mega` builds `m68ksim` from it. The Arduino side (`arch/m68k-mega/arduino/`) needs avr-gcc and avrdude.

**`esp32-wroom-32e`: Espressif toolchain, QEMU and esptool**

- `xtensa-esp32-elf-gcc`: Espressif's crosstool-NG release (we use GCC 16.1.0). Unpack it and put its `bin/` on PATH. The Makefile calls `xtensa-esp32-elf-gcc`, so if your release names the binary `xtensa-esp-elf-gcc`, put a symlink under the old name.
- `qemu-system-xtensa`: Espressif's QEMU fork (`-machine esp32`); stock QEMU won't do. Only needed for `run` and the regression suite.
- `esptool`: `pip install esptool` (or `pipx`). Used to make the boot image and to write the flash.
- WiFi is optional. Without the blobs the build just goes ahead without WiFi (and the QEMU regression still runs). For WiFi, put Espressif's prebuilt WiFi libraries and ESP-IDF headers (from Arduino-ESP32 3.3.2) in `~/tools/esp32-wifi-blobs` and lwIP 2.2.0 in `~/tools/lwip-2.2.0`; override with `WIFI_BLOBS=` / `LWIP_DIR=`, or pass `WIFI=0` to switch it off.

**`rpi-pico`: arm-none-eabi-gcc, CMake and the Pico SDK**

```sh
sudo apt install cmake gcc-arm-none-eabi libnewlib-arm-none-eabi build-essential
git clone --recurse-submodules https://github.com/raspberrypi/pico-sdk ~/tools/pico-sdk
export PICO_SDK_PATH=$HOME/tools/pico-sdk
make ARCH=rpi-pico
```

`--recurse-submodules` matters: TinyUSB (the USB serial console), the CYW43 Wi-Fi driver and lwIP are submodules of the SDK. The commands are built from the SDK's headers too, so there's no building them without the SDK. The SDK version we built against isn't pinned yet.

**`z80-pc8801`, running the tests: Wine + Xvfb**

```sh
sudo apt install wine xvfb xdotool imagemagick
```

Download M88 (the "M88p2 for Windows" build) from [retropc.net/cisc/m88](http://retropc.net/cisc/m88/) and unpack it; it's a Windows program and Wine runs it as it is. The harness looks for everything in one fixed directory, `~/work/pc88` (set at the top of `winerun.py` if you want it elsewhere):

```
~/work/pc88/
├── M88.exe      from the M88 archive
├── N88.ROM      32KB  } the ROM images M88 loads from its own directory
├── DISK.ROM     2KB   } (not in this repo, and not ours to hand out; bring your own)
└── FONT.ROM     2KB   } `tools/mkfont.py` builds one from a Windows bitmap font (the paths in it are hard-coded for Windows; edit them), or bring your own
```

You don't need `M88.ini`; M88 writes one itself. (We once hit a page fault with a hand-placed one, cause unknown, so leave it out.) `winerun.py boot` copies the disk images from `arch/z80-pc8801/disks/` into this directory as `tizix_a.d88` / `tizix_b.d88` every time, so those two files are overwritten. `winerun.py` uses podman if it's there and plain host Wine if not; either way it draws on a virtual display (`:99`) and never touches your real screen.

**`m68k-x68000`, running the tests: Wine + Xvfb**

```sh
sudo apt install wine xvfb xdotool imagemagick mtools dosfstools
```

XM6G (the Type G build of XM6) is a Windows program that Wine runs as it is. The harness looks for it in `~/tools/xm6/` (set `XM6_DIR` to change that), together with two ROM images that are not in this repo and not ours to hand out:

```
~/tools/xm6/
├── xm6g.exe
├── IPLROM.DAT   the X68000 IPL-ROM (128KB)
└── CGROM.DAT    the character generator ROM
```

XM6G shows a compatibility warning when the CGROM is not a genuine one; the harness clicks "continue" for you. `xm6run.py` starts XM6G on its own virtual display (`:98`, `X68K_DISPLAY` to change) and never touches your real screen, keyboard or mouse. It doesn't read the screen either: the kernel keeps a copy of everything it prints in a 4KB ring at `$0FF000`, and the script reads that ring out of the XM6G process memory (read-only). Wine must be able to open `/proc/<pid>/mem`, which is the case when the harness started XM6G itself.

**Where the images for real hardware end up**

Paths are from the top of the tree, after `make ARCH=<arch>`. `build/` and the images are git-ignored, so they're never in the checkout; you always build them.

| ARCH | What you write | Where it is | How it goes onto the board |
|---|---|---|---|
| `z80-tkboard` | kernel ROM (32KB) | `arch/z80-tkboard/boot.rom` | a ROM writer, into the board's ROM |
| | SD card image (4MB) | `arch/z80-tkboard/sdcard.img` | `dd` to the whole SD device (Rufus "DD image" on Windows); `make ARCH=z80-tkboard flash` prints the same steps |
| `m68k-mega` | kernel, as a C array for the Arduino sketch | `arch/m68k-mega/rom.h`, copied into `arch/m68k-mega/arduino/MEGA2560_68000_DTACK_TEST/` | build and upload that sketch to the Mega2560 (the kernel lives in the sketch, not on the card) |
| | SD card image (32MB, optional) | `build/arch/m68k-mega/obj/disk.img` | `dd` to the SD device |
| `m68k-x68000` | 2HD floppy image (1,261,568 bytes, FAT12, 1024-byte sectors) | `build/arch/m68k-x68000/obj/disk.xdf` | open it in XM6G's FDD0, or write it to a real 2HD disk (the boot sector is a normal X68000 one, so any tool that writes `.xdf` images will do) |
| `esp32-wroom-32e` | the whole 4MB flash (kernel at 0x1000, FAT disk at 0x100000) | `build/arch/esp32-wroom-32e/obj/flash.bin` | `esptool --chip esp32 -p /dev/ttyUSB0 write-flash 0x0 flash.bin` (the Makefile's `make ARCH=esp32-wroom-32e flash PORT=...` writes the same pieces, but is marked untested there) |
| `rpi-pico` | firmware | `kernel.uf2` at the top of the tree (copied from `arch/rpi-pico/build/`) | BOOTSEL, then copy it to the Pico's drive |
| | SD card image (32MB) | `arch/rpi-pico/sdcard.img` | `dd` to the SD device, or from the running Pico: press `x` in the 16-second boot countdown and send it by XMODEM |

Before you `dd` anything, check the device name with `lsblk`. A wrong `of=` wipes a disk.

**Check it**

`./configure` lists everything that's missing in one go, and `sh python/run_regress.sh` skips (and says why) any target whose tools it can't find, so a partly-installed machine still runs the parts it can.

### Docker

There's a Dockerfile in `docker/` (Ubuntu 24.04) with the whole toolchain baked in: the official SDCC 4.5.0 binaries, m68k-elf binutils 2.30 + gcc 8.3.0 built from pinned GNU sources, and the simulators. The tizix source isn't inside the image — just mount your tree at `/tizix`. Podman works too (add `:Z` to the mount on SELinux).

#### build the Z80 targets and m68k-mega, and run the regression suite
```sh
docker run --rm -v "$PWD":/tizix tizix
docker run --rm -v "$PWD":/tizix tizix make ARCH=z80-tkboard
docker run --rm -it -v "$PWD":/tizix tizix make run # boot z80pack and play with it
```

To build the image yourself (`sh docker/build.sh`) you'll need rocket68, since it's not in this repo.
Anything that touches real hardware (dd'ing an SD card, burning ROMs, flashing the Mega) happens on your host, not in the container.

## Running it

```sh
make run                          # z80pack: boot in cpmsim
make ARCH=z80-tkboard run            # z80-tkboard: boot in tzemu (Ctrl+A X quits); run-gui opens a window
(cd arch/z80-pc8801/tools && python3 -u winerun.py boot)   # z80-pc8801: boot in M88 under Wine + Xvfb (after make ARCH=z80-pc8801; see Testing)
make ARCH=msx run                 # msx: boot in openMSX (after make ARCH=msx)
make ARCH=z80-trs80 run          # z80-trs80: boot in xtrs (DEVICE=model4p is the default; the shell is on this terminal, Ctrl+] quits)
make ARCH=z80-zxspectrum run      # z80-zxspectrum: boot in MAME (DEVICE=plus3 is the default; the emulator opens its own window)
make ARCH=z80-amstradcpc run      # z80-amstradcpc: boot in MAME (DEVICE=cpc6128 is the default; |CPM is typed for you)
make ARCH=z80-rc2014 run          # z80-rc2014: boot in MAME (DEVICE=romwbw is the default; this terminal is the serial terminal, type 2 at RomWBW's prompt, Ctrl+] quits)
make ARCH=z80-gb run              # z80-gb: boot in MAME (DEVICE=mbc3a is the default; arrows, A = button A, S = B, Enter = START, Right Shift = SELECT)
make ARCH=m6502 run               # m6502: boot in MAME (DEVICE=nes is the default; the same keys as z80-gb)
make ARCH=m68k-mega run           # m68k-mega: boot in m68ksim (Ctrl+] to quit)
make ARCH=esp32-wroom-32e run     # esp32: boot in Espressif's QEMU (Ctrl-A x to quit)
```

**Raspberry Pi Pico W** (`rpi-pico`) has no simulator; it runs on the real board. Hold BOOTSEL while plugging it in and copy `kernel.uf2` to the drive that shows up. The console is the Pico's USB serial port (USB CDC; any terminal program will do). After boot there's a 16-second countdown: press `x` during it to enter the XMODEM SD flasher, then send `sdcard.img` with XMODEM (CRC) from the terminal. It writes the image raw to the SD card from sector 0 and reboots, so you can update the card without pulling it out.

Without an SD card the root is a FAT image inside the firmware (`/bin`, `/etc`, `/root`, ... built by `arch/rpi-pico/tools/mkflashfs.sh`), writable and kept across reboots; flashing a new `kernel.uf2` resets it. Commands that can't run as separate programs on this port yet (`ls`, `cat`, `echo`, `cp`, `mv`, `rm`, `mkdir`, `touch`, `df`, `sync`, `uptime`) are built into the kernel. GPIO 16-19 (the SD card's SPI) and 23/24/25/29 (the Wi-Fi chip) are refused. With `picotool` installed, `picotool load -f -x kernel.uf2` flashes the board without pressing BOOTSEL.

## Testing

```sh
sh python/run_regress.sh          # the regression suite: pty tests on z80pack (cpmsim), guards, tzcc runtime tests,
                                  #   then the z80-tkboard (tzemu), m68k-mega (m68ksim) and esp32-wroom-32e (QEMU) sections
                                  #   (REGRESS_SKIP_ESP32=1 skips the ESP32 one)
sh python/run_regress.sh --clean  # start over with a fresh disk image
TIZIX_ARCH=z80-tkboard python3 python/test_args.py   # most tests run on z80-tkboard too
python3 python/test_args.py m68k-mega             # cross-target tests take the target as an argument
```

PC-8801 has its own harness (it needs `wine` and `xvfb`, plus `M88.exe` and the ROM images in `~/work/pc88`):

```sh
make ARCH=z80-pc8801
cd arch/z80-pc8801/tools
python3 -u winerun.py boot                    # boot tizix on M88 (about a minute)
python3 -u winerun.py tests pc88_tests.txt    # RESULT: n / m PASS (23 / 23 at the moment)
```

X68000 (XM6G and the ROM images in `~/tools/xm6`):

```sh
make ARCH=m68k-x68000
python3 -u arch/m68k-x68000/tools/xm6run.py tests arch/m68k-x68000/tools/x68k_tests.txt   # n passed, 0 failed
```

NES (`m6502`, MAME):

```sh
make ARCH=m6502 selftest    # a kernel that does file operations through every FatFs overlay, then the SD image is checked: selftest: PASS
```

tizix-mcu / mcu-low (no emulator of the whole system; the Uno test needs the board, the PIC tests need `gputils` and `gpsim`):

```sh
make ARCH=avr-uno test      # Uno: serial smoke test against the real board on /dev/ttyACM0 (close the terminal first)
make ARCH=mcu-low test      # PIC12F683, nothing but the PC: the reference machine, the tzsh converter and the host command
                            #   (mcu-low/vm/test_vm.py, mcu-low/host/test_tzlow.py), then the firmware in gpsim:
                            #   vm_test.py (programs run), node_test.py (the bare link), link_test.py (link + machine together)
make ARCH=mcu-low linktest  # only the link + machine test
```

Each prints `ok` / `FAIL` lines and `0 failure(s)` at the end. A new bytecode instruction goes into `mcu-low/vm/nodevm.py` (reference) first, then `vm.asm`, and the same program must give the same pin edges in both.

## What's where

| Path | What's inside |
|---|---|
| `src/` | The kernel every target shares (scheduler, kexec, VFS, pipes, FatFs) |
| `arch/<arch>/` | Per-target code (startup, console, disk, Makefile) |
| `arch/m68k-x68000/` | Sharp X68000 port (boot sector, IOCS console and disk, tests, `XM6.md`) |
| `arch/m68k-mega/arduino/` | Firmware for the Arduino Mega2560 that drives the 68000's bus |
| `arch/rpi-pico/` | Raspberry Pi Pico W port. The kernel is built with CMake against the Pico SDK (`CMakeLists.txt`); the Makefile drives that and builds the commands and the SD card image |
| `user/` | Source for the commands, `sh` included |
| `tzcc/` | tzcc, our C compiler for the Z80 (it also has an x86-64 backend, used only to test itself with `make x86test`) |
| `python/` | Tests and debugging tools (`tz80.py` is a single-step Z80 debugger: [docs/z80-z80pack/tz80.md](docs/z80-z80pack/tz80.md)) |
| `docs/` | One page per ARCH: structure, implementation notes, how to run it, open issues ([index](docs/README.md)); also [tzemu, our emulator](docs/tzemu.md), [what each command does](docs/commands.md) and [the packages](docs/packages.md) |
| `release/` | The script that copies the release ports to the branch `main` |
| `docker/` | The Dockerfile and helper scripts |
| `tzemu/` | Our own emulator, a git submodule: [docs/tzemu.md](docs/tzemu.md) |

## Things to watch out for

- File names play by FAT rules: **case doesn't matter**, and it's **8.3 names only** (long file names are turned off, `FF_USE_LFN 0`). `README.TXT` and `readme.txt` are the same file, and files you create on tizix end up in upper case (for example, `ls /root` shows `HISTORY`).
- A command line can be 47 characters at most.
- Two commands joined by a pipe can pass at most 4KB (the shell says so when it cuts the output off). Three or more run one after the other through a temporary file, without that limit. A pipe and `>` don't go on the same line.
- m68k-x68000: it needs a 1MB X68000 at least, and it relies on the ROM's IOCS (console, floppy, and the 100Hz Timer-C tick), so it only boots from FDD0 with the IPL-ROM present. Details, the boot sequence and the IOCS facts we verified are in `arch/m68k-x68000/XM6.md`. Only FDD0 is a FAT volume: no hard disk, no RTC (the clock starts at 1970-01-01), RAM above 1MB is unused. It has only been run on XM6G, never on a real X68000. Other emulators (XEiJ, MAME, the MiSTer core) haven't been tried; reports are welcome. tizix doesn't use Human68k at all: it boots straight from the floppy's boot sector and talks to the ROM's IOCS, so Human68k programs won't run on it and it isn't a Human68k replacement.
- m68k-mega: the Mega firmware's timer (Timer5) has to tick at the same rate as the kernel's `TICK_HZ` (25 by default).

## Credits

- **TK** — project owner; wrote the very early code, and steers the design and the real-hardware work.
            @TK_Developer  https://x.com/TK_Developer

- **Google Gemini** (AI Mode)
- **Anthropic Claude** — Claude Sonnet 5, Claude Opus 5 and Claude Opus 5.5

## Thanks

tizix stands on the shoulders of others. Big thanks to:

- **[FatFs](https://elm-chan.org/fsw/ff/)** by ChaN — the FAT file system module tizix uses (`src/ff*`).
- **[z80pack](https://github.com/udo-munk/z80pack)** by Udo Munk — the Z80 simulator (cpmsim) that z80-z80pack runs on. The board simulator we used before tzemu was built on its Z80 core.
- **[rocket68](https://github.com/habedi/rocket68)** by Hassan Abedi — the MC68000 CPU core inside m68ksim.
- **[M88](http://retropc.net/cisc/m88/)** by cisc — the PC-8801 emulator the `z80-pc8801` port is developed and tested on.
- **j80** (PC-8000 series emulator) by Shigekazu HIRAO (HAL8999) — we used it for our PC-8001 experiments (a ROM boot loader, the PC-8012-02 RAM board).
- **XM6** by PI. (2001-2006, and again since 2022) and **XM6 TypeG** by GIMONS — the X68000 emulator the `m68k-x68000` port is developed and tested on. PI. also published the XM6 source, which we read to check how the FDC and the disk behave.
- **[QEMU](https://www.qemu.org/)** and Espressif's fork of it (`qemu-system-xtensa -machine esp32`) — the simulator behind the `esp32-wroom-32e` regression tests; the plain QEMU also runs the `x86-ia16` ones, and tzemu is built on it.
- **[MAME](https://www.mamedev.org/)** — the emulator the `z80-zxspectrum`, `z80-amstradcpc`, `z80-rc2014`, `z80-x1`, `z80-pcw`, `z80-enterprise`, `z80-samcoupe`, `z80-sharpmz`, `z80-pc6001`, `z80-gb` and `m6502` ports are developed and tested on.
- **[MouseBiteLabs](https://github.com/MouseBiteLabs/Game-Boy-Cartridges)** — the open Game Boy MBC3 cartridge design (CC BY-SA 4.0) the `z80-gb` port is built for.
- **[PCjs](https://www.pcjs.org)** © 2012-2026 [Jeff Parsons](https://github.com/jeffpar) — the IBM PC emulator in the browser that `x86-ia16` was first run on an 8088 with, and that runs the browser demo (`web/ibm-pc-xt/`).
- **[GLaBIOS](https://github.com/640-KB/GLaBIOS)** by 640KB (GPL v3) — the open-source PC/XT BIOS the browser demo boots with.
- **[font8x8](https://github.com/dhepper/font8x8)** by Daniel Hepper (public domain) — the CGA font of the browser demo.
- **[SDCC](https://sdcc.sourceforge.net/)** — the Small Device C Compiler, for the Z80 kernel and tools.
- **[GCC](https://gcc.gnu.org/)** and **[GNU Binutils](https://www.gnu.org/software/binutils/)** — the m68k-elf toolchain and the host compiler.
- **[mtools](https://www.gnu.org/software/mtools/)** and **[dosfstools](https://github.com/dosfstools/dosfstools)** — for building the FAT disk images.
- **[Arduino](https://www.arduino.cc/)** (AVR core, avr-gcc, avrdude) — for the Mega2560 bus-host firmware.
- **[FUZIX](https://github.com/EtchedPixels/FUZIX)** — for the inspiration.

## About the msx port

MSX2 with 64KB of RAM and a 3.5" 2DD floppy (720KB, FAT12). It uses the machine's own disk ROM (DSKIO) for the disk and the BIOS only to set up the 80-column text screen, so it needs a disk interface in the machine and nothing else. `make ARCH=msx` builds `arch/msx/msx2-64kb-2dd/disks/tizix.dsk`; `make ARCH=msx run` starts openMSX with it.

- **Boot.** The boot sector loads `s2` (sector 1), which installs a small disk trampoline at 0x8C78, reads the kernel (sectors 2-65) through it into RAM below 0x8000 and jumps in. The trampoline switches pages 0 and 1 to the BIOS ROM and the disk ROM for each DSKIO call and back to RAM afterwards, so the kernel keeps all 64KB.
- **Console.** The name table of SCREEN 0 is written straight through the VDP ports. Keys are scanned from the vblank interrupt (60Hz) out of the keyboard matrix; the cursor keys are turned into `ESC [ A/B/C/D` so `vi` and the shell history work. No key repeat, no kana.
- **Why there is a sector cache.** The disk ROM keeps interrupts off for the whole of a DSKIO call (0.2-0.3 s for even one sector), and a key pressed and released inside that window is never seen. A command load is 8-10 such calls, so keys were dropped badly after `vi`, `date` and `:`. On a machine with 128KB of VRAM (MSX2 normally has it) the 80-column text screen leaves about 96KB of VRAM unused; tizix keeps recently read sectors there (192 slots, write-through, tags at 0x07000). A sector that is in the cache is copied from VRAM in a few milliseconds without calling the disk ROM at all. The first run of a command still loads from the disk; later runs do not. With 64KB of VRAM the cache switches itself off and everything works as before, just with the drops.
- **Limits.** The cache doesn't notice a floppy being swapped; reboot after changing disks. 50Hz machines run the clock 17% slow (`TICK_HZ` is 60). Only MSX2/2+ is the target (MSX1 later; the R800 of the turboR isn't one). Real hardware hasn't been tried.
- **`vi`.** The `:` line is read by resident code, so nothing is loaded from the disk between `:` and Enter (the overlay for `:w` / `:q` loads after Enter).

## About the z80-trs80 port

The TRS-80 Model 4P (1983, Z80 at 4MHz, 64KB of RAM, floppy drives) is one of the machines tizix runs on the way back to 8-bit hardware. `make ARCH=z80-trs80` (`DEVICE=model4p` is the default; each machine is a directory under `arch/z80-trs80/`) builds a JV3 disk image, and `make ARCH=z80-trs80 run` boots it on xtrs with the shell on your terminal. `python/test_z80_trs80.py` is the regression test (6 checks, all passing on the first run of the port).

- **Boot.** The Model 4P's boot ROM reads one 256-byte sector (track 0, id 1) to 0x4300 and jumps there. That address is inside the area the kernel wants (0x0100-0x7FFF), so the boot sector first moves its second half to 0xF000, and that code reads the kernel (127 sectors) from the floppy controller by polling, with interrupts off.
- **Memory.** Map 2 gives RAM at 0x0000-0xF3FF, the keyboard at 0xF400 and the screen at 0xF800, so the layout is the same as the MSX port: kernel from 0x0100, process blocks from 0x8000. The last 4KB block (0xF000-) is left alone, so about 28KB of the 64KB go to processes.
- **Disk.** 256-byte sectors, 18 a track. Sector 1 is the boot sector, and from sector 2 on there is one 720KB FAT12 volume (a FatFs sector is two disk sectors); the kernel sits in its reserved sectors.
- **Console.** The screen is 80x24 text written straight into video memory (`ESC [ H/J/K` work); the keyboard matrix is scanned from the 30Hz timer interrupt. The TRS-80 has no `| \ [ ] { } ~ ` _ ^`, so they are on Clear + `Q W E R T Y U I O P`; Break is Ctrl+C and Left is backspace. The UART (19200 baud) is a second console: everything printed goes there too and bytes received are read as keys, which is how the test drives the shell through xtrs's `-serial` option.
- **Limits.** No key repeat, no cursor, nothing tried on a real machine, and `vi` is not tuned for this screen.

## About the z80-zxspectrum port

The ZX Spectrum +3 (1987, Z80 at 3.5MHz, 128KB of RAM, a 3" disk drive) is the machine here that has no text mode at all: the screen is a 256x192 bitmap, so the console draws its own characters. `make ARCH=z80-zxspectrum` (`DEVICE=plus3` is the default) builds a DSK image, and `make ARCH=z80-zxspectrum run` boots it on MAME. `python/test_z80_zxspectrum.py` is the regression test (14 checks: symbols, the arrow keys, `vi`, a background job).

- **Boot.** The +3 ROM's Loader reads track 0 sector 1 (512 bytes, whose bytes must add up to 3 mod 256) to 0xFE00 and calls 0xFE10. That code switches to the all-RAM configuration, reads the kernel (64 sectors) and the screen code from the uPD765 by polling (trying again while the drive is still spinning up), and jumps to 0x0100. MAME's +3 Loader does not boot from the disk, so `tools/mamezx.lua` does the Loader's part there.
- **Memory.** In all-RAM configuration 0 the CPU sees banks 0, 1, 2, 3, so the layout is again the MSX one: kernel from 0x0100, process blocks from 0x8000, about 28KB for processes. The screen is bank 5, which the CPU only sees at 0x4000 in configuration 2 (banks 4, 5, 6, 3). Bank 3 at 0xC000 is the same in both, so the last 4KB block (0xF000-) holds the code that draws: it switches to configuration 2 with interrupts off and a private stack, draws, and switches back. The font and a text copy of the screen are there too.
- **Disk.** 40 tracks, one side, 9 sectors of 512 bytes: sector 0 is the boot sector, then one 180KB FAT12 volume with the kernel and the screen code in its reserved sectors. The disk driver (uPD765 commands, polled) is in the same 0xF000 block because the kernel itself has no room left under 32KB.
- **Console.** 32x24 characters in white on black (an 8x8 cell with a 5x7 font; `ESC [ H/J/K` work, and a cursor is shown while the shell waits for a key). The keyboard is scanned from the 50Hz frame interrupt and from the idle loops, which wait for the next frame with `ei; halt` (the ZX interrupt is a short pulse that a DI section misses). Symbol Shift gives the symbols printed on the keycaps (`| \ { } [ ] ~ ^ _` are Symbol Shift + `S` `D` `F` `G` `Y` `U` `A` `H` `0`, in that order), Caps Shift + 5 6 7 8 are the cursor keys, Caps Shift + 0 is backspace, Caps Shift + Space (BREAK) is Esc, and both shifts with a letter give a control character (with C: Break). On a 32-column screen `vi` writes 31 columns and leaves the file name off its status line.
- **Typing on MAME.** MAME maps host keys one to one onto Spectrum keys (so host Shift + 6 would be Caps Shift + 6, a cursor key), and its natural keyboard has no way to type the +3 ROM's E-mode symbols (`| { } [ ] ~ \`). `tools/mamezx.lua` therefore takes the keyboard over: each host key press becomes the character it gives on the host keyboard (Japanese layout by default, `TZ_KBD=us` for US), typed as the Spectrum keys that give it in tizix and held until tizix has scanned it, so nothing is lost while the disk code has the interrupts off. Alt + a key is Symbol Shift + that key, for the keys MAME cannot see on a Japanese keyboard (yen and ro: `|` is Alt+S, `\` is Alt+D, `_` is Alt+0).
- **Limits.** No key repeat, 32 columns (so `vi` is cramped), the disk motor is never turned off, a sector costs a turn of the disk unless the next ones on the track come in the same command (booting takes about 20 seconds and starting `vi` about 10, as on a real +3), and nothing has been tried on a real machine. The 180KB disk has about 18KB left after the commands.

## About the z80-amstradcpc port

The Amstrad CPC 6128 (1985, Z80 at 4MHz, 128KB of RAM, a 3" disk drive) is a close relative of the ZX Spectrum +3 (Amstrad made the +3, with the same floppy controller), so this port is the +3 one with the machine-specific parts swapped. `make ARCH=z80-amstradcpc` (`DEVICE=cpc6128` is the default) builds a DSK image, and `make ARCH=z80-amstradcpc run` boots it on MAME. `python/test_z80_amstradcpc.py` is the regression test (8 checks).

- **Boot.** `|CPM` at the BASIC prompt makes AMSDOS read track 0 sector 0x41 (a "system format" disk) to 0x0100 and jump to it. That code moves itself to 0x9000, turns both ROMs off, reads the kernel (64 sectors) and the screen code from the uPD765 by polling, and jumps to 0x0100.
- **Memory.** RAM configuration 1 (banks 0, 1, 2, 7): kernel from 0x0100, process blocks from 0x8000. The screen is bank 3, which the CPU only sees at 0x4000 in configuration 3 (banks 0, 3, 2, 7); bank 7 at 0xC000 is in both, so the last 4KB block (0xF000-) holds the code that draws, the disk driver, the font, the key tables and a text copy of the screen, as on the +3. Banks 4-6 are not used yet.
- **Disk.** 40 tracks, one side, 9 sectors of 512 bytes (ids 0x41-0x49): sector 0 is the boot sector, then one 180KB FAT12 volume with the kernel and the screen code in its reserved sectors. The CPC has no terminal count to the controller, so a read or write that ends at its last sector reports "end of cylinder", which is taken as success.
- **Console.** 80x25 characters in mode 2 (640x200, white on black, the +3 port's font; `ESC [ H/J/K` work, and a cursor is shown while the shell waits for a key). The gate array interrupts 300 times a second and keeps the request until it is taken, so nothing is lost in a DI section; the ISR scans the keys on every second one (150Hz) and passes one in six on, so the clock and the scheduler run at 50Hz. Keys go into a 128-character queue. Shift gives the symbols printed on the keys, Control + a letter is a control character (Control + C is Break), Caps Lock toggles capitals, the cursor keys send `ESC [ A-D` and DEL is backspace. `make run` starts MAME with its natural keyboard (each host key arrives as its character); with `MAME_OPTS=""` the host keys stand for the CPC keys at the same place.
- **Limits.** No key repeat, the disk motor is never turned off, and nothing has been tried on a real machine.

## About the z80-rc2014 port

The RC2014 is a modular Z80 computer built from cards on a backplane, with a large community of builders. This port targets the common RomWBW setup (a Zed or Zed Pro: the 512K RAM / 512K flash module running RomWBW, the SIO/2 serial module and the Compact Flash module). `make ARCH=z80-rc2014` (`DEVICE=romwbw` is the default) builds a 4MB raw CF image, and `make ARCH=z80-rc2014 run` boots it on MAME with your terminal as the RC2014's serial terminal. `python/test_z80_rc2014.py` is the regression test (13 checks: symbols, `vi`, a background job).

- **Boot.** Boot from disk 2 (the CF card) at RomWBW's prompt. RomWBW reads the card's sector 2 (its boot info: load address, end, entry) and loads sector 3, a 512-byte loader, to 0xA000. The loader turns interrupts off, reads the kernel from sectors 4-67 to 0x0100 with the CF card's own registers, and jumps to it. RomWBW is not used after that.
- **Memory.** The 64KB RomWBW leaves mapped (its user bank below 0x8000, its common bank above) is plain RAM, so the layout is the z80pack one: kernel from 0x0100, process blocks from 0x8000.
- **Disk.** The card is one 4MB FAT12 volume starting at sector 0, with the boot info, the loader and the kernel in its reserved sectors. The driver uses 8-bit transfers and LBA, polled.
- **Console.** SIO/2 channel A at 115200 8N1 (as RomWBW sets it). Received bytes come in by interrupt into a 256-byte ring.
- **Timer.** The RC2014 has no timer of its own, so SIO/2 channel B is the timer: it sends bytes to nothing, and its "transmitter empty" interrupt comes once a byte. With the Dual Clock module's CLOCK2 (channel B's clock) at 0.3072MHz, that is 436 interrupts a second; every 7th is a 62Hz tick. On MAME the run script and the test set CLOCK2 through a config file; on a real RC2014 it is the CLOCK2 jumper.
- **On MAME.** `run` and the test start MAME without an X display: with one, MAME (SDL) opens an empty full-screen window even with `-video none`, and the desktop looks frozen when that window is touched. MAME is run with `nice`, as it takes about one CPU core.
- **Limits.** Nothing tried on a real machine; CLOCK2 must be set to 0.3072MHz (at the default 7.3728MHz the clock runs 24 times too fast); channel B cannot be used for anything else.

## About the z80-gb port

The Game Boy (1989) is the smallest machine here: a Sharp SM83 (a Z80 relative without IX/IY, the shadow registers, the block instructions or IN/OUT), 8KB of work RAM, a 160x144 screen and no keyboard. The port targets a real cartridge that anyone can build, the [MouseBiteLabs](https://github.com/MouseBiteLabs/Game-Boy-Cartridges) Game Boy MBC3 Type A board: 2MB of M29F160 flash, 32KB of battery-backed SRAM and the MBC3's clock. `make ARCH=z80-gb` (`DEVICE=mbc3a` is the default) builds `arch/z80-gb/mbc3a/tizix.gb` (2MB), and `make ARCH=z80-gb run` boots it on MAME. `python/test_z80_gb.py` is the regression test (29 checks: pipes, background jobs, files written and read back, `vi` saving a file, the clock, the soft keyboard on the screen). The details are in [arch/z80-gb/mbc3a/README.md](arch/z80-gb/mbc3a/README.md).

<img src="arch/z80-gb/mbc3a/screenshots/shell.png" width="320" height="288" alt="tizix on the Game Boy (MAME): a pipe, a background job, ps and df, and the soft keyboard">

- **Console.** 20x18 characters on the background layer, and a soft keyboard on the window layer in the spirit of the name entry screens of old RPGs (our own layout): the d-pad moves the arrow, A types the key, B is backspace, START is Enter, SELECT shows or hides the keyboard. Three pages (`abc`, `ABC`, `#@!`) plus SPC, ^C and ESC; the key typed blinks twice. VRAM is written only in VBlank.
- **Memory.** The kernel is in ROM banks 0 and 1, its data in work RAM. The four 8KB SRAM banks at 0xA000 are the four process blocks; every stack is in work RAM, so the kernel can switch banks under a process.
- **Commands from ROM.** The coreutils and `vi` are built by tzcc for the SM83 to run straight from a ROM bank each, as on a machine with a ROM disk; a process's SRAM block holds only its data (and `vi`'s text). The shell is an SDCC image in its block.
- **Disk.** The disk is the cartridge flash itself: a 486KB FAT12 volume, written as a log because the flash is erased only by 64KB sectors. A sector write goes to the next slot of a 64KB log sector; when its 127 slots are used, each part of the disk that has slots in it is rebuilt into a spare sector and the old one erased. A power cut in the middle is cleaned up at the next boot. FatFs with writing does not fit in one 16KB ROM bank, so a script splits it over two.
- **On MAME.** MAME's `gameboy` has no flash chip, so `tools/flash.lua` plays one (the AMD command cycles); `tools/run.py --flash-out FILE` keeps what was written. If an input method (IBus/Mozc and the like) is on, it can swallow the letter keys that stand for A and B: switch it to the plain keyboard while you play.
- **Limits.** Nothing tried on a real Game Boy or cartridge (the flash writes included). On the chip an erase takes about a second with interrupts off, so a key pressed then can be lost. Four processes at most.

## About the m6502 port (NES / Famicom)

The NES / Famicom (1983) is the only 6502 machine here: a Ricoh 2A03 at 1.79MHz, 2KB of RAM, and a picture processor that shows only tiles and sprites. There is no frame buffer, and the picture processor's memory can be reached only while it is not drawing. The port is for a cartridge of our own design, made of parts of the time: a 32KB PRG ROM and a 32KB CHR ROM (28C256), a 62256 SRAM as four 8KB banks at 0x6000, and an SD card bit-banged through one 74-series latch at 0x5000. `make ARCH=m6502` (`DEVICE=nes` is the default) builds `arch/m6502/nes/tizix.nes`, and `make ARCH=m6502 run` builds the SD card image (the commands in `/bin`) and boots both on MAME.

<img src="arch/m6502/nes/screenshots/shell.png" width="512" height="480" alt="tizix on the NES (MAME): ls, uname, a redirect, a pipe, ps, and the soft keyboard">

- **Console.** 30x28 characters on the background layer. The soft keyboard is the Game Boy port's (the same pages, keys and buttons), in the second name table under the text. The NES has no interrupt for a line of the screen, so the NMI waits for sprite 0 to switch to the keyboard. That wait takes most of the CPU while the keyboard is shown: SELECT hides it, and everything runs faster. The keyboard appears when the shell first waits for a key.
- **Compiler.** The kernel and the commands are built with SDCC 4.5.0 for the 6502 (`-mmos6502`). SDCC gives every function static memory; `tools/cstack.py` overlays it by call depth (a compiled stack) so that the kernel fits in the 2KB. `tools/negidx.py` checks for a code generator bug with negative indexes.
- **Memory.** SRAM bank 0 is the kernel's. Banks 1 to 3 hold one process each (the shell and two commands); a command is an 8KB image loaded from `/bin`.
- **FatFs in the CHR ROM.** The 32KB PRG ROM holds the kernel, the system calls and the C library, but not FatFs. FatFs is in the CHR ROM as 16 overlays (`overlays.txt`) that run in a 4KB slot of bank 0. The CHR ROM can be read only through the picture processor, so an overlay is read in vertical blank, or, while the keyboard is shown, in the keyboard's rows of the screen (they go black for a moment). While the keyboard is hidden, a copy of each overlay is kept in the SRAM banks no process uses, and read back from there.
- **Pipes and vi.** `A | B` runs A into a temporary file, then B from it: there is no free bank for a pipe buffer. `vi` (29x21) edits and saves. The shell's history is off for now.
- **On MAME.** The image says mapper 3 (CNROM), and `tools/run.lua` plays the rest of the cartridge: the latch, the RAM banks and the SD card. `tools/run.py --headless` types into the soft keyboard and reads the console; `make ARCH=m6502 selftest` is the test.
- **Limits.** The cartridge has not been built, so nothing has run on a real console. It is slow: about 7 seconds to boot (18 the first time on a new SD image) and a second or more for a small command. `wc` on a 16KB file takes about 40 seconds with the keyboard hidden, because it reads one character at a time. Three processes at most.

## About the x86-ia16 port

A real-mode (16-bit) port for PCs with a BIOS. It is the one that grew out of a "what is the smallest thing that still looks like tizix" question, and it keeps using the shared kernel in `src/`.

- **Console.** Output goes to the CGA/VGA text screen and to COM1 (the 16550 is probed at boot and skipped when it isn't there). Input comes from the keyboard or from COM1. On an AT-class machine the keyboard is read straight from the 8042 (Japanese JIS layout table). On an IBM PC or PC/XT (BIOS model byte FFh, FEh or FBh) it is read from the 8255 (port 0x60, acknowledged through port 0x61), with the US 83-key layout. ANSI escapes (`ESC[2J`, `ESC[r;cH`, `ESC[K` ...) are interpreted, so `vi` works on the screen.
- **Boot.** `stage1` (the boot sector) loads `stage2`, which loads the kernel. Drive 0x00 is read with CHS; drive 0x80 and up (hard disk, USB stick, SD card) with the INT 13h extensions. Put the 1.44MB image at the start of the medium, no partition table.
- **Memory.** The conventional memory above the kernel is a pool of 4KB blocks; a command takes as many blocks as its image, bss and 2KB of stack need. The number of blocks and of process slots (up to 24) follows the memory the BIOS reports. `free` shows both. Memory above 1MB is reported but not used (a plain 8086 real-mode program cannot reach it).
- **IBM PC / PC/XT (8088).** `make FDD=pcxt` builds a 360KB 5.25" image without the network commands. It boots to the shell on PCjs's IBM PC 5150 (256KB, CGA); `ls`, pipes and `vi` work. The CPU is an 8088, so hand-written assembly must stay 8086-only: QEMU's CPU runs 386 instructions that an 8088 does not, so QEMU tests do not catch them. `crt0.s` and `tz/drvtty.S` start with `.arch i8086,jumps`, so that a long conditional jump is not emitted in its 386 form (`0F 8x`, which an 8088 runs as `POP CS`).
- **Things to know.** Assembly routines must save and restore ES/DS (ia16-gcc keeps pointers in them across calls). The kernel has a per-process syscall stack, which is what makes pipes work.
- **Networking (experimental).** `netpoc` talks to an NE2000 under QEMU's user-mode NAT (`-netdev user -device ne2k_isa,iobase=0x300`): ARP and ICMP ping work. A TCP/IP stack for the shared `curl`, `nc` and `dig` is planned.
- Design notes, the verification report and the real-hardware notes are in `arch/x86-ia16/diff/` and `arch/x86-ia16/REALHW.md`.

## About the x86-i386-unreal port (unreal mode)

Why put tizix on an x86 PC at all, when Linux and the BSDs run there just fine? Two reasons:

- **A hobby: a second life for old PCs.** Plenty of PCs have no job left. Giving one a small system you can read from end to end, and having fun with it, is the point.
- **Groundwork.** It is a stepping stone toward an x86 kernel that we plan to develop on a separate line later.

**What unreal mode is.** On a 386 or later, the CPU keeps a hidden limit for each segment register. Switch to protected mode for a moment, load DS/ES/FS/GS with 4GB-limit descriptors, and come straight back to real mode: the segments still have the 4GB limit. The machine is in plain real mode again (BIOS calls, 16-bit code, the usual segment:offset), but a 32-bit offset can now reach any byte of the first 4GB. It is not an official CPU mode, but every 386 and later behaves this way. `arch/x86-i386-unreal/xmem.s` sets it up at boot and checks it with a write/read round trip above 1MB; the boot banner says `unreal mode: ok`.

**What this port has today.**

- **Floor: a 386 and 4MB.** The kernel stops with a message on anything smaller. QEMU runs it with 128MB; the Dell PowerEdge T105 we use as the real-hardware bench has 2GB, all of it visible to unreal mode.
- **The kernel's C is compiled by tzcc**, our own compiler (its 16-bit x86 backend), not by ia16-gcc. ia16-gcc assumes the stack and data segments are the same (SS = DS), which is a dead end for what comes next: putting a process's data above 1MB is planned as a tzcc memory model for unreal mode. The commands are still built with ia16-gcc.
- **High memory today**: `mmio` reads and writes any physical address (PCI device registers near 4GB included; `lspci -v` lists them). Ordinary programs cannot keep their own data above 1MB yet.
- **Serial**: an interrupt-driven 16550 driver for COM1 and COM2 with receive buffers, so waiting programs sleep instead of spinning, and a paste does not lose bytes. The console and the modem share it; `sercon off` hands COM1 over to a modem on a machine with one serial port.
- **Networking through an RS-232C modem**, the way a PC of that era would: `ntpdate`, `curl`, `telnet` dial out with `ATDT host:port`, and `telnetd` answers incoming calls (`RING` / `ATA`) and shares the console with the caller. A Raspberry Pi with a USB serial adapter running `python/at_modem.py --serial /dev/ttyUSB0 --listen 2323` stands in for a WiFi modem.
- **Looking after it from a distance**: files go over the serial line by XMODEM (`rx`), `sysup` rewrites the boot area (boot sector, stage2, kernel) after checking the disk format, and `reboot` restarts through INT 19h without going through the BIOS POST (a machine with a dead CMOS battery would otherwise wait for F1). `arch/x86-i386-unreal/tools/t105_update.py` puts this together: send what changed, rewrite the kernel, reboot, wait for the prompt. `tools/test_interactive.py` runs the same regression suite on QEMU or, with `TIZIX_SERIAL=/dev/ttyS0`, on the real machine over the cable.

## About tizix-mcu (microcontrollers)

A separate, tiny line of tizix for microcontrollers, in [`mcu/`](mcu). It shares no source with `src/`: there is no kernel, no file system and no process model, only a shell, a few builtin commands, a script interpreter and the peripherals as nodes under `/dev`. The first target is the Arduino Uno / Nano (ATmega328P: 32KB flash, 2KB RAM). The point is the same skill everywhere: devices hang under `/dev`, and `echo 1 > /dev/gpio/13` works on the Uno the way it will on a PIC and on the main tizix. Details: [mcu/README.md](mcu/README.md).

**Why it exists.** A script is longer than the same thing in C or assembler, and that is the price: in return the same script means the same thing on every chip (an interpreter on the Uno, compact bytecode on a PIC, `tzsh` on the main tizix), so nothing has to be rewritten per part. The smallest parts (PIC12F class, DIP-8) are a separate line, [`mcu-low/`](mcu-low) (see below): bytecode in EEPROM, a tiny virtual machine in assembler, and a host command that makes them look like tizix.

A feature joins the language only if every target can express it or a `config.h` switch can leave it out.

**Build, write, talk to it** (an Uno on `/dev/ttyACM0`; `PORT=` changes it; needs `avr-gcc`, `avrdude`, `picocom`):

```
make ARCH=avr-uno             # build, with the flash size (limit 32256 bytes, under Optiboot)
make ARCH=avr-uno flash       # write it through the Optiboot bootloader
make ARCH=avr-uno run         # flash, then open the console (leave picocom with Ctrl-A Ctrl-X)
make ARCH=avr-uno test        # serial smoke test against the real board
```

Only one program can hold the serial port: close the terminal before `flash` or `test`.

**What you see at the prompt.**

```
[/]# ls                      # everything, recursively, in columns: /bin/…  /blink.sh  /dev/gpio/2 …
[/]# cat /blink.sh           # a baked-in script's text
[/]# echo 1 > /dev/gpio/13   # drive pin D13 (0, 1, in, up); cat /dev/gpio/13 reads it
[/]# echo 500 > /dev/timer/0/limit    # timer 0: limit (ms), finish (flag), repeat (0 one-shot, 1 periodic)
[/]# tzsh blink.sh           # run a script (also tzsh /blink.sh); Ctrl-C stops it
```

**The script language (`tzsh`).** C-like control around shell-like commands, values are strings (numbers are 16 bit, only where you add or compare):

```
setup { echo 1 > /dev/timer/0/repeat; echo 500 > /dev/timer/0/limit; }   // once
intr  { echo 0 > /dev/timer/0/finish; if (/dev/gpio/13 == "0") { echo 1 > /dev/gpio/13; } else { echo 0 > /dev/gpio/13; } }
loop  { n = n + 1; if (n == 1000) { echo "1000 rounds"; n = 0; } }       // forever; write it last
```

`intr` runs between statements after the timer finishes (the interrupt itself only raises `/dev/timer/0/finish`). `while`, `if / else if / else`, `break`, `exit`, `NAME = value [+|- value]` and `> /dev/...` are the rest. The source is [user/tzsh/tzsh_core.c](user/tzsh/tzsh_core.c); [user/tzsh/conformance/mcu.sh](user/tzsh/conformance/mcu.sh) is its self-test, run on the board by `make ARCH=avr-uno test`.

**Your own scripts.** Put a `.sh` file in `mcu/scripts/` and add it to `SCRIPT_FILES` in `mcu/avr-uno/Makefile`; it is baked into flash under its file name and shows up in `ls` as `/NAME.sh`. (Sending a script to the board without rebuilding is planned, task #363.)

**Configuration (planned).** Today every feature is built in: about 17KB of the 32KB flash and 564 bytes of RAM. To reach smaller parts (PIC16/12 class), each target will get a `config.h` that switches features on and off with `#define`s (the shell, `ls`/`cat`, the interpreter, `intr`, background jobs, a log) and sets limits (`NVARS`, `VALLEN`); a disabled feature removes its code, tables and RAM. A menuconfig-style TUI that writes `config.h` is planned after that (tasks #365, #367). Background jobs with a boot-time `run.sh` are task #364, and a ring log is #366.

## About tizix-mcu-low (PIC12F class)

For parts with no room for a shell or an interpreter (RAM of a hundred bytes, an 8-deep stack), in [`mcu-low/`](mcu-low). The script is compiled on the PC to **4-bit-opcode bytecode** (one byte per instruction: the upper nibble is the operation, the lower the operand), stored in the chip's **EEPROM** and run by a small **virtual machine written in assembler**. The same `.sh` that runs on the Uno (a subset of `tzsh`: `setup / intr / loop`, `echo` to `/dev/gpio/N` and `/dev/timer/0/*`, `if / else`, counters, messages) turns into 17 to 51 bytes for a blink. The first target is the **PIC12F683** (the PIC16F84A is next); parts without EEPROM are out.

- **One wire.** The host talks to the chip over a single pin (GP2), 500 baud 8N1, half duplex: the host is master, a frame is a command byte (bit 7 = write, low 7 bits = node) plus a value byte for a write, and the chip answers with exactly one byte. Nodes 0 to 6 are the machine's bit nodes (`gpio/0,1,4,5,3`, `timer/0/finish`, `timer/0/repeat`); `0x20/0x21` is the EEPROM pointer and data, `0x22` the output ring, `0x23` stop / restart.
- **Size.** `vm.asm` (machine and link in one firmware) is 790 of 2048 words; the A/D converter is not implemented yet.
- **Host command.** [`mcu-low/host/tzlow.py`](mcu-low/host/tzlow.py) (Python, pyserial): `ls`, `cat PATH`, `echo V > PATH`, `load FILE.sh|.s` (compile, write to EEPROM, read back, restart), `dump`, `stop`, `start`, and a `[pic]# ` prompt when run with no command. The wiring: USB serial RX on the line, TX through 1k to 4.7k onto the line (the host hears its own bytes and skips them). Writing the firmware to a real chip is not wired up yet (`make flash` is a placeholder; no PICkit2 tool here), and the host has not been tried on hardware.

```
make ARCH=mcu-low                          # assemble the machine (vm), the bare link (node) and the first blink; prints words used
make ARCH=mcu-low DEVICE=pic12f683 size    # DEVICE= picks the chip (a directory in mcu-low/)
make ARCH=mcu-low run                      # the host command against a pretend device on this PC (no hardware)
make ARCH=mcu-low run PORT=/dev/ttyUSB0    # ... or against a chip on the link
```

## License

MIT — see [LICENSE](LICENSE). FatFs (`src/ff*`) has its own 1-clause BSD-style license.
