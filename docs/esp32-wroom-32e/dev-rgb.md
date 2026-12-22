# The RGB LED as `/dev/rgb` (ESP32)

Many ESP32 boards carry one addressable RGB LED (a WS2812, also sold as
"NeoPixel"). On tizix it is a device node: write three numbers to `/dev/rgb`
and the LED takes that colour. No special command is needed, so the LED works
with anything that can write a file: `echo` at the shell prompt, a redirection
in a shell script, or a program of your own.

This page covers the `esp32-wroom-32e` and `esp32-s3` ports
(see [README.md](README.md) and [../esp32-s3/README.md](../esp32-s3/README.md)).

## Quick start

At the tizix prompt on the board:

```
echo 20 0 0 > /dev/rgb        red, dimmed
echo 0 20 0 > /dev/rgb        green
echo 0 0 20 > /dev/rgb        blue
echo 255 255 255 > /dev/rgb   full white (bright: don't stare into it)
echo 0 0 0 > /dev/rgb         off
```

`ls /dev` lists `rgb` next to `null` and `gpio/`.

## What to write

One line: red, green and blue, in that order, each from 0 to 255.

```
echo R G B > /dev/rgb
echo R G B PIN > /dev/rgb
```

- **R G B**: 0 is off and 255 is full brightness. The LED is very bright at
  full power. Values of 10 to 40 are easy on the eyes and still show the
  colour clearly.
- **PIN** (optional): the GPIO the LED's data line is on. Leave it out to use
  the board's own LED:

  | Port | Default pin | Boards it matches |
  |---|---|---|
  | `esp32-wroom-32e` | GPIO 16 | Freenove ESP32-WROOM-32E |
  | `esp32-s3` | GPIO 48 | ESP32-S3-DevKitC-1, Freenove ESP32-S3 |

  On another board, look up which GPIO its RGB LED is on in the board's
  schematic and give that number. To drive a single WS2812 you have wired up
  yourself, connect its data input to a free GPIO and name that pin.

Only numbers are accepted. Colour names (`echo red > /dev/rgb`) are refused
on purpose, so that every program speaks the same simple format. If you
want names, put them in a script (see [below](#a-script-on-top-rgbsh)).

### Messages

| You wrote | You get |
|---|---|
| `echo 300 0 0 > /dev/rgb` | `rgb: R G B must be 0..255` |
| `echo red > /dev/rgb`, `echo 1 2 > /dev/rgb` | `usage: echo R G B [PIN] > /dev/rgb (0..255)` |
| `echo 1 2 3 99 > /dev/rgb` (a pin the chip doesn't have) | `esp32-rgb: no such GPIO` |
| anything, while `esp32d` is not running | `rgb: esp32d is not running (/etc/rc, or esp32d &)` |

The pin check is the same one `/dev/gpio` uses. Pins the system needs (the
flash, the console) are refused as well.

Reading `/dev/rgb` returns nothing: the LED cannot report its colour.

## Before you start: `esp32d`

`/dev/rgb` needs the `esp32d` helper daemon running. The `/etc/rc` that ships
with both ports starts it:

```
# esp32-* daemon (comment out if unused)
esp32d &
```

Check with `ps`: there should be an `esp32d` line. If you have commented it
out or killed it, start it again by hand with `esp32d &`. Only one copy ever
runs; a second `esp32d &` quietly exits.

## From shell scripts

Because it is just a file, `/dev/rgb` works in `tzsh` scripts with a
redirection:

```
# blink.sh - blink the LED green ten times
i=0
while [ $i -lt 10 ]; do
    echo 0 20 0 > /dev/rgb
    sleep 1
    echo 0 0 0 > /dev/rgb
    sleep 1
    i=$((i + 1))
done
```

```
tzsh blink.sh
```

The ESP32 has two cores. `tzsh -b` runs a script on the second one and gives
the prompt straight back, so the LED goes on blinking while you keep using
the shell:

```
tzsh -b blink.sh
ps                  the script shows up as "tzsh -B ..."
kill N              stop it (N is its number in the ps list)
```

The script's writes to `/dev/rgb` are handed to the first core, which owns
the devices, so they behave exactly as they do from the prompt.

### A script on top: `rgb.sh`

`/root/tzsh/rgb.sh` is a small example. It takes the same arguments as the
older `esp32-rgb` command, colour names included, turns them into numbers and
writes them to `/dev/rgb`:

```
tzsh /root/tzsh/rgb.sh cyan
tzsh /root/tzsh/rgb.sh 0 20 0
tzsh /root/tzsh/rgb.sh blue 48
tzsh /root/tzsh/rgb.sh off
```

| Name | R G B |
|---|---|
| `red` | 20 0 0 |
| `green` | 0 20 0 |
| `blue` | 0 0 20 |
| `yellow` | 20 20 0 |
| `cyan` | 0 20 20 |
| `magenta` | 20 0 20 |
| `white` | 20 20 20 |
| `off` | 0 0 0 |

The script checks its arguments itself and prints `rgb: usage: ...` or
`rgb: R G B must be 0..255` the way the command did. It is a reasonable
starting point for scripts of your own: it shows `case`, `if`/`elif`,
`$((...))` and a redirection to a device.

The other example scripts in `/root/tzsh` (`test*.sh`, `sub_*.sh`) are the
ones the regression tests run.

## How it works

The WS2812 is controlled by a single wire carrying 24 bits (green, red and
blue, 8 bits each, most significant bit first). Each bit is one pulse lasting
1.25 µs: a 0 is high for about 0.35 µs and a 1 for about 0.7 µs. When the line
stays low for more than about 50 µs, the LED takes the 24 bits it has received
as the new colour. So all 24 bits must go out in one unbroken run of about
30 µs.

That timing is far too tight for a shell script toggling `/dev/gpio/48`: every
write is a system call that takes tens of microseconds, so the LED would read
each gap as the end of the data. (`echo 1 > /dev/gpio/48` does nothing
visible for this reason.) The pulses have to come from code that runs with
interrupts off for those 30 µs.

That code lives in `esp32d`, the daemon that owns the ESP32's peripherals.
The kernel only checks and forwards:

```
echo 0 255 0 > /dev/rgb
        |
        v
kernel: /dev/rgb  checks "R G B [PIN]" (numbers, 0..255)
        |         and sends the request "rgb 0 255 0" to the mailbox "esp32d"
        |         (the writer sleeps until the reply)
        v
esp32d: checks the pin, sets it to output, sends G R B as 24 pulses
        with interrupts off, then holds the line low (latch)
        |
        v
reply: 0 = done, or the error text (printed on the console)
```

The pulse lengths are counted in CPU cycles, so the CPU clock is read from the
clock registers before sending. On the ESP32 it is 80 MHz with WiFi up and
40 MHz without. The ESP32-S3 normally runs at 240 MHz.

The source:

| File | What it does |
|---|---|
| `src/dev.c` (`rgb_exec`) | Parses and checks the line, sends it to `esp32d` |
| `src/vfs.c` | Creates the `/dev/rgb` node (ports that define `PLAT_DEVD`) |
| `src/fatcmd.c` | `> /dev/rgb` from the shell and from `tzsh` |
| `arch/esp32-wroom-32e/cmd/rgb.c` | The pulse train (shared with `esp32-s3`) |
| `arch/esp32-wroom-32e/cmd/esp32d.c` | The daemon and its request table |
| `user/tzsh/rgb.sh` | The example script |

## Troubleshooting

- **Nothing lights up, no message.** Check that you are on the LED's pin. Some
  boards put it on a different GPIO, and some have none at all; give the pin
  number explicitly to try. Some boards also have a solder jumper that
  connects the LED, so check the board's documentation.
- **The colours are swapped (red shows as green).** The LED takes its bytes as
  G, R, B, which is what nearly all WS2812 parts expect. A board with an RGB
  (not GRB) part would show red and green swapped. Note what you see and
  report it with the board's name.
- **`esp32d is not running`.** Start it with `esp32d &`, or uncomment its line
  in `/etc/rc` and reboot.
- **Under QEMU** everything runs and reports success, but there is no LED to
  look at.

## Limits

- One LED. A strip of several WS2812s would need a longer write (3 numbers per
  LED). That is not supported yet.
- The Raspberry Pi Pico W (`rpi-pico`) has no RGB LED on the board and no
  `/dev/rgb`; its pins are under `/dev/gpio/N` as usual.
- The other ESP32 peripherals (PWM, ADC, I2C, SPI) still use the `esp32-*`
  commands. Moving them under `/dev` the same way is planned.
