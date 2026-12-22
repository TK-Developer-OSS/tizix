# PIC12F class (arch/mcu-low → mcu-low/)

tizix-mcu-low, for parts with no room for a shell or an interpreter.  The first target is the PIC12F683
(internal 4MHz, 2048 words of program memory, an EEPROM); the PIC16F84A is next.  Parts without an EEPROM are out.
A `tzsh` script is compiled on the PC to bytecode, stored in the EEPROM, and run by a small virtual machine in
assembler.  It runs in gpsim; `make ARCH=mcu-low test` checks it on the PC (the commit log says the link test passes).
Nothing has run on a real chip yet.

`arch/mcu-low/Makefile` forwards every goal to `mcu-low/<DEVICE>/` (default `DEVICE=pic12f683`).

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Build | `make ARCH=mcu-low` | gpasm assembles `vm.asm` (with `vm/examples/blink.s` in its EEPROM), `node.asm` and `blink.asm`; prints the words used. |
| Virtual machine | `mcu-low/pic12f683/vm.asm` | The bytecode machine and the one-wire link in one firmware: 790 of 2048 words. |
| Reference machine | `mcu-low/vm/nodevm.py` | The same machine in Python, with an assembler and a disassembler.  A new instruction goes here first. |
| Converter | `mcu-low/vm/tzsh2bc.py` | The subset of `tzsh` the machine can express → bytecode.  Anything else is an error. |
| Bare link | `mcu-low/pic12f683/node.asm` | The pins as nodes over the one-wire line, without the machine. |
| Host command | `mcu-low/host/tzlow.py` | `ls`, `cat PATH`, `echo V > PATH`, `load FILE.sh` or `.s`, `dump`, `stop`, `start`, and a `[pic]# ` prompt. |
| Tests | `vm/test_vm.py`, `host/test_tzlow.py`, `pic12f683/{vm,node,link}_test.py` | The reference machine and converter, the host command, then the firmware in gpsim. |

Nodes of the PIC12F683 machine:

| Node | What |
| --- | --- |
| 0, 1, 2, 3 | GP0, GP1, GP4, GP5 |
| 4 | GP3 (input only) |
| 5, 6 | Timer finish, timer repeat |
| 0x20, 0x21 | EEPROM pointer, EEPROM data |
| 0x22 | The output ring (a 16-byte ring in RAM at 0x50) |
| 0x23 | Stop / restart |

GP2 is the link itself.  GP0 and GP1 are also the programmer's pins.

## Implementation notes

- **4-bit opcodes.**  Each instruction is one byte: the upper nibble is the operation, the lower the operand.  A blink
  script becomes 17 to 51 bytes.
- **Conditions skip.**  A true condition runs the next instruction, normally a jump, so `if` is a fixed two-byte
  pattern.  No interrupt may come between `LDA` and the compare after it.
- **One wire.**  GP2 at 500 baud 8N1, half duplex.  The host is the master.  A frame is a command byte (bit 7 = write,
  low 7 bits = node), plus a value byte for a write.  The chip answers with exactly one byte.
- **Two implementations, one behaviour.**  The Python machine and `vm.asm` must give the same pin edges for the same
  program.
- **The host makes it look like tizix.**  `tzlow.py` turns `/dev/...` paths into frames.  With `--sim` it talks to a
  pretend device on the PC (the reference machine).

## Running it

- Needs `gputils` and `gpsim` for the build and tests, and Python with pyserial for the host command.
- `make ARCH=mcu-low test` runs everything on the PC; `make ARCH=mcu-low linktest` runs only the link test.
- `make ARCH=mcu-low run` starts the host command against the pretend device.  `PORT=/dev/ttyUSB0` uses a chip on the
  link instead.
- Wiring: the USB serial adapter's RX on the line, its TX through 1k to 4.7k onto the line.  The host hears its own
  bytes and skips them; pass `--no-echo` to `tzlow.py` for a driver that does not echo.

## Open issues

Not done:
- Writing the firmware to a real chip: `make flash` is a placeholder (no PICkit2 tool is installed).
- The host command has not been tried on hardware.
- The A/D converter (`LDA adc0-3` stops at `fault`).
- The PIC16F84A.
