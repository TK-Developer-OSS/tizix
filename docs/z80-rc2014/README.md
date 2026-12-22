# RC2014 with RomWBW (arch/z80-rc2014/romwbw)

tizix on an RC2014 in the common RomWBW setup: a Z80 at 7.3728MHz, the 512K RAM / 512K flash module with RomWBW (Zed or Zed Pro), the Dual Clock module, the SIO/2 serial module and the Compact Flash module.
It runs on MAME 0.264 (`rc2014zedp`) to the shell on a serial terminal.  `python3 python/test_z80_rc2014.py` has 13 checks (symbols, `vi`, a background job), all passing when the port was added.
It has never run on a real RC2014.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Card image | `make ARCH=z80-rc2014` → `disks/cf.hd` | A 4MB raw CF image: one FAT12 volume (1KB clusters) from sector 0 (`disks/fat.img`, `mkfatdisk.sh`).  Its reserved sectors hold the boot info, the loader and the kernel (`mkdisk.py`). |
| Boot | RomWBW, `boot.s` | At RomWBW's prompt, boot disk 2 (the card).  RomWBW reads sector 2 (the boot info) and loads sector 3, `boot.s`, to 0xA000.  `boot.s` turns interrupts off, reads the kernel (sectors 4-67) to 0x0100 with the CF registers, and jumps there.  RomWBW is not used after that. |
| Kernel start | `crt0.s` | IM 1, the fixed vectors; the rest is shared (`arch/common-z80`).  RomWBW's code at the top of RAM is overwritten like the rest. |
| Console | `console.c`, `crt0.s` | SIO/2 channel A at 115200 8N1, as RomWBW set it.  Sending is polled; received bytes come in by interrupt into a 256-byte ring. |
| Disk | `diskio.c` | The CF module (ports 0x10-0x17), 8-bit transfers, LBA, polled.  FatFs sector = card sector.  `/dev/fda` and `/dev/fdb` are both the card. |
| Timer | `crt0.s` | SIO/2 channel B's "transmitter empty" interrupt; every 7th is a tick (`TICK_HZ=62`). |

The card:

| Sector | Contents |
| --- | --- |
| 0 | The FAT12 boot sector (BPB) |
| 2 | RomWBW's boot info: signature 0xA55A, load 0xA000-0xA200, entry 0xA000, label `tizix` |
| 3 | `boot.s`, loaded by RomWBW to 0xA000 |
| 4-67 | The kernel, loaded by `boot.s` to 0x0100 |

Memory map:

| Address | Use |
| --- | --- |
| 0x0100-0x7FFF | Kernel (RomWBW's user bank) |
| 0x8000- | Process blocks (RomWBW's common bank) |
| 0x8D96, 0x8D97 | Receive ring head and tail |
| 0x9F00-0x9FFF | Receive ring (256 bytes, on a page boundary) |
| 0xA000-0xA1FF | `boot.s`, during the boot only |

## Implementation notes

- **The loader goes to 0xA000.**  RomWBW's own loader runs at 0x8000, and its buffers and stack reach past 0x9000; a
  load there would overwrite it.
- **The 64KB RomWBW leaves mapped is plain RAM.**  The bank ports (0x78-0x7C) are not touched, so the layout is the
  z80pack one.
- **SIO/2 channel B is the timer.**  The RC2014 has no timer (no CTC on a Zed / Zed Pro).  Channel B sends bytes to
  nothing, and its "transmitter empty" interrupt comes once a byte.  A byte is 11 bits at the channel's clock / 64.
  With CLOCK2 at 0.3072MHz that is 436 interrupts a second, and every 7th is a tick (62Hz).
- **The receive ring needs no locking.**  The ISR is the only reader of the SIO receiver and writes the head;
  `console.c` writes the tail.  The ring is 256 bytes on a page boundary, so the index wraps by itself.  An overflow
  overwrites the oldest byte; an overrun is reset in the ISR.
- **The CF card's own registers.**  `boot.s` sets 8-bit mode again (a reset card has it off).  512 bytes move with two
  `inir` / `otir`.

## Running it

- `make ARCH=z80-rc2014 run` (`DEVICE=romwbw` is the default) boots MAME with this terminal as the RC2014's serial
  terminal.  It needs `socat`.
- ROM: RomWBW 3.0.1's `RCZ80_std.rom` (in `Binary/` of the RomWBW release) on MAME's rompath as
  `rc2014zedp/rcz80_std_3_0_1.rom`.  It is not in this repository.
- To boot: type `2` (IDE0, the card) at `Boot Selection?`, then Enter at `Slice`.
- Ctrl+] leaves the terminal and stops MAME.  `PORT` sets the TCP port (default 20140).
- SIO/2 channel A is on a MAME null modem whose other end is a TCP socket; socat joins the terminal to it.
- **MAME runs with no X display.**  With one, MAME (SDL) opens an empty full-screen window even with `-video none`, and
  the desktop looks frozen when that window is touched.  MAME takes about one CPU core and runs at nice 19.
- CLOCK2 is set to 0.3072MHz through a MAME config file in a temporary directory (run script and test).
- The disk is copied first; the repository's image is not changed.
- The test answers RomWBW's prompts itself and types as a terminal would.  `RC_V=1` prints every screen.
- On a real RC2014: write `disks/cf.hd` to a CF card (for example with `dd`), set CLOCK2 to 0.3072MHz with its jumper,
  and boot it the same way.

## Open issues

Provisional (check on a real machine):
- The whole boot path and the CF timing on a real card; nothing has been tried on real hardware.

Known:
- CLOCK2 must be 0.3072MHz.  At the default 7.3728MHz tizix still runs, but its clock runs 24 times too fast and the
  interrupts take about a tenth of the CPU.
- SIO/2 channel B cannot be used for anything else.

Not done: other RC2014 configurations (only `DEVICE=romwbw` exists).
