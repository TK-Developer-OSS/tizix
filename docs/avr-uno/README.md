# Arduino Uno / Nano (arch/avr-uno → mcu/avr-uno)

tizix-mcu on an Arduino Uno or Nano: ATmega328P at 16MHz, 32KB flash, 2KB RAM, a USB serial console at 115200 8N1.
This is not the main tizix kernel.  It is a separate, tiny line with no kernel, no file system and no processes:
a shell, a few builtin commands, the `tzsh` script interpreter, and the peripherals as nodes under `/dev`.
It runs on the real board; there is no emulator.  `make ARCH=avr-uno test` is a serial smoke test against the board.

`arch/avr-uno/Makefile` only forwards every goal to `mcu/avr-uno/`.  The sources and the full notes are in
[mcu/README.md](../../mcu/README.md).

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Build | `make ARCH=avr-uno` → `mcu/avr-uno/build/mcu.hex` | avr-gcc `-Os`.  Prints the flash used and stops if it passes 32256 bytes (the 512B Optiboot area). |
| Shell and commands | `mcu/common/` (`main.c`, `shell.c`, `cmds.c`, `io.c`) | Portable C.  Every command is a builtin and a key in a table, not a path: `help ls cat echo sleep free tzsh`. |
| `/dev` | `mcu/common/dev.c` | A small fixed table of nodes; there is no file system. |
| Chip layer | `mcu/avr-uno/hal.c` | Console on USART0 (interrupt-driven receive into a 32-byte ring, polled transmit), the 1ms tick on Timer0, the GPIO registers. |
| Scripts | `user/tzsh/tzsh_core.c`, `mcu/tools/script2c.py`, `mcu/scripts/` | The interpreter, shared with the main tizix.  Scripts are baked into flash as C strings and show up as `/NAME.sh`. |
| Test | `mcu/avr-uno/tests/smoke.py` | Serial checks on the board: the banner, `echo`, errors, `ls` layout, `/dev` listing, a script, and `user/tzsh/conformance/mcu.sh`. |

I/O map:

| Node | Pins | Notes |
| --- | --- | --- |
| `/dev/gpio/2..7` | D2-D7 (PORTD) | `0`, `1`, `in`, `up`; `cat` reads the level |
| `/dev/gpio/8..13` | D8-D13 (PORTB) | D13 is the on-board LED |
| `/dev/gpio/14..19` | A0-A5 (PORTC) | Used as digital pins |
| `/dev/timer/0/{limit,finish,repeat}` | Timer0 | Limit in ms; one shot unless repeat is 1 |
| (none) | D0, D1 | The USB serial console |

## Implementation notes

- **Same skill everywhere.**  `echo 1 > /dev/gpio/13` works here as it will on a PIC and on the main tizix.  The gpio
  grammar follows `src/gpiodev.h`.
- **A missing node is an error.**  A node a target does not have gives `no such device`, never a silent no-op.
- **Interrupts only raise a flag.**  The timer interrupt sets `/dev/timer/0/finish`; the script's `intr` block runs
  between statements afterwards.
- **A language feature must fit every target.**  It joins only if every target can express it, or a `config.h` switch
  can leave it out.
- **Values are strings.**  They become 16-bit numbers only in `+ -` and comparisons; an out-of-range number stops the
  script with status 255.

## Running it

- Needs `avr-gcc`, `avr-libc`, `avrdude`, and `picocom` for `run`.  The board is on `/dev/ttyACM0`; `PORT=` changes it.
- `make ARCH=avr-uno flash` writes through the Optiboot bootloader.  `make ARCH=avr-uno run` flashes, then opens
  picocom (leave with Ctrl-A Ctrl-X).
- Only one program can hold the serial port: close the terminal before `flash` or `test`.
- Opening the port resets the Uno (DTR); the smoke test waits for the banner first.
- `tzsh blink.sh` runs a baked-in script; Ctrl-C stops it.  To add one, put it in `mcu/scripts/` and add it to
  `SCRIPT_FILES` in `mcu/avr-uno/Makefile`.

## Open issues

Not done:
- pwm (D5 and D6 are on Timer0, which is the tick), adc, i2c, spi, uart as a node, eeprom.
- Typing tzsh statements at the prompt, and `VAR=/dev/...` outside scripts.
- Tasks and preemption, background jobs with a boot-time `run.sh`, a ring log.
- Sending a script to the board without rebuilding.
- A per-target `config.h` to switch features off, and a menuconfig-style tool for it (planned).
