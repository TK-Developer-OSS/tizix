# tzemu - our own emulator

[tzemu](https://github.com/TK-Developer-OSS/tzemu) emulates the machines tizix runs on.  From now on we make the emulators
ourselves, one machine at a time, instead of depending on a different program for each port.  The first is `z80-tkboard`,
the homebrew Z80 board.  The other ports stay on the emulators named on their pages until tzemu has their machine.

tzemu is QEMU 11.2.0 with a Z80 CPU and the board added.  It is an unofficial build: not part of QEMU, and not endorsed by
the QEMU project.  From QEMU it has the fast CPU core, the gdb stub, the monitor and the snapshots.

It takes the place of `z80boardsim`, which was built on z80pack's Z80 core.  `z80-z80pack` still runs on z80pack's own
`cpmsim`: there z80pack is the machine.

## Structure

| Part of the board | In tzemu |
| --- | --- |
| Z80 at 8MHz | All documented instructions, and the undocumented ones programs use.  Clock cycles are counted, but the CPU runs as fast as the PC allows |
| 32KB ROM, 32KB RAM | `boot.rom` is loaded as it is, the same file that goes into the ROM writer |
| SD card | `sdcard.img`, the same file that goes onto the card.  What tizix writes stays in it |
| FT245 USB serial | The terminal, or a window |
| Timer | An interrupt every 10ms of real time |
| ESP-WROOM-02 (WiFi) | Built in.  It answers the AT commands and opens TCP connections from the PC |

## Install it

On Ubuntu:

```sh
sudo apt install git gcc python3 python3-venv ninja-build pkg-config libglib2.0-dev flex bison
sudo apt install libpixman-1-dev libgtk-3-dev libsdl2-dev     # for the window; leave them out for the terminal only

make tzemu                            # fetches and builds it the first time, and puts it in arch/z80-tkboard/
```

tzemu is a git submodule of tizix, in `tzemu/`; `make tzemu` fetches it when that directory is empty, and
`make ARCH=z80-tkboard run` does all of this by itself when there is no tzemu yet.  The first build also
fetches QEMU, and takes some minutes and about 400MB in `tzemu/work/`.  `make tzemu TZEMU_DIR=DIR` uses a tzemu in another
place.  To move to a newer tzemu: `git submodule update --init tzemu`, remove `tzemu/work/`, and `make tzemu` again.

## Run tizix on it

```sh
make ARCH=z80-tkboard                 # boot.rom and sdcard.img
make ARCH=z80-tkboard run             # in the terminal
make ARCH=z80-tkboard run-gui         # in a window
```

A countdown goes by, and then the prompt `[/root]#` appears.

| Keys in the terminal | |
| --- | --- |
| Ctrl+A, then X | Quit |
| Ctrl+A, then C | To the monitor and back |
| Ctrl+C | Goes to tizix |

Close the window to quit `run-gui`.  The board has no video output, so the window is not a picture of its screen: it is a
terminal of 80 by 24 characters on the board's serial console.

## Network

```
[/root]# net &
net: ESP link ok
[/root]# telnet 192.168.1.10 80
```

`net &` starts the network daemon, as on the real board.  After that `telnet`, `tzftp`, `dig` and the others work.  There is
nothing to set up on the PC, and no access point to join; `wifi SSID PASSWORD` always succeeds.  tizix can reach what the PC
can reach, also servers on the PC itself (`127.0.0.1`).

To use a real ESP module on a USB serial adapter (9600 bps) instead, start tzemu by hand with a second `-serial`:

```sh
cd arch/z80-tkboard
./tzemu-system-z80 -display none -serial mon:stdio -serial /dev/ttyUSB0 \
    -bios boot.rom -drive if=sd,format=raw,file=sdcard.img
```

## Debugging

- **Monitor** (Ctrl+A, then C): `info registers` shows the Z80's registers and the clock cycles so far (`T`), `x/16xb 0x8d00`
  the memory, `stop` and `cont` hold the machine and let it go on.
- **gdb**: add `-s -S`, and connect a gdb that knows the Z80 with `target remote :1234`.
- **Snapshots**: with a qcow2 image (`qemu-img convert -O qcow2 sdcard.img sd.qcow2`, then `format=qcow2`), `savevm NAME` in
  the monitor keeps the whole machine, and `-loadvm NAME` goes on from there.  Network connections are not kept.
- For one instruction at a time on the `z80-z80pack` machine there is also [tz80](z80-z80pack/tz80.md).

## Tests

`TIZIX_ARCH=z80-tkboard python3 python/test_vi.py` runs one of the tests on tzemu, and `python/run_regress.sh` has a
z80-tkboard section.  Two emulators cannot use the same `sdcard.img` at once; the second one stops with an error about a lock.

## Open issues

- A delay loop ends too soon, because the CPU is much faster than 8MHz.  The WiFi serial line is not affected: it follows
  the clock cycles.
- The SD card has no write busy time, and the timer is an exact 10ms, not the PIC's signal of the real board.  Neither can be
  tested here.
- The WiFi module has one connection at a time, and no SSL and no server.
