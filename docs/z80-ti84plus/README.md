# Texas Instruments TI-84 Plus (arch/z80-ti84plus)

tizix on a TI-84 Plus calculator: Z80, 64 flash pages of 16KB (1MB), a 96x64 LCD (16x8 text), the link port as the console.
It runs on the z80e emulator (KnightOS, MIT) through our small frontend `tools/tizsim`, to the shell.
`python3 python/test_z80_ti84plus.py` is the regression test (7 checks).  It has never run on a real calculator.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Image | `make ARCH=z80-ti84plus` → `rom.bin` | The 32KB kernel image (flash pages 0-1), then the FAT12 image `flashdisk.img` (pages 2-61, 960KB). `tools/romsize.py` checks that the kernel fits in 32KB. |
| Kernel start | `crt0.s` | Vectors at 0x0000 and 0x0038-0x006C, the memory mapping (ports 4-7), the link assist receive interrupt, the first timer. The kernel runs in place from flash (XIP). |
| Console | `console.c` | The link assist: receive by interrupt into a 256-byte ring, transmit polled. Every console byte also goes to the LCD. |
| LCD | `console.c` | The T6A04 in the 6-bit mode (ports 0x10 / 0x11): 16 x 8 text in 6x8 cells, a 5x7 font, scrolling by the Z register. |
| Disk | `diskio.c`, `_ti_xfer` in `crt0.s` | Sectors read from the flash pages through bank A; writes go to a RAM overlay. |
| Timer | `crt0.s` | The first timer, about 512Hz (port 4 speed, port 3 mask bit 1). `TICK_HZ=512`. |
| Emulator frontend | `tools/tizsim.c`, `tools/z80e-tizix.patch` | Runs `rom.bin` on libz80e and connects the link assist to stdin / stdout. |

The port shares the `ARCH_Z80BOARD` branches of `src/` (the same memory map and ring buffer as arch/z80-tkboard).

Memory map:

| Address | Use |
| --- | --- |
| 0x0000-0x3FFF | Flash page 0 (fixed): the kernel's lower half, `_ti_xfer` |
| 0x4000-0x7FFF | Bank A (port 6): flash page 1, the kernel's upper half; mapped to a disk or overlay page only inside `_ti_xfer` |
| 0x8000-0xBFFF | Bank B (port 7): RAM page 1 |
| 0xC000-0xFFFF | RAM page 0 (port 5) |
| 0x8C68-0x8D67 | The overlay table (in free kernel RAM, `src/kmem.h`) |
| 0x9F00 | The console receive ring (256 bytes) |

| Port | Use |
| --- | --- |
| 0x08 | Link assist enable |
| 0x09 | Link assist status (bit 4 rx_ready, bit 5 tx_ready) |
| 0x0A / 0x0D | Link assist RX / TX |
| 0x10 / 0x11 | LCD command / data |

## Implementation notes

- **The console is the link port.**  z80e emulates the calculator's timer but not the link cable.  So the console is the
  link assist, the hardware the calculator uses to talk to a PC.
- **The kernel runs from flash.**  The kernel is 32KB in flash pages 0-1, the same 32KB ROM + 32KB RAM layout as
  arch/z80-tkboard.
- **`_ti_xfer` must live in page 0.**  It maps a flash or RAM page onto bank A (0x4000) for a 512-byte copy.  Bank A
  holds the kernel's upper half, so the routine is below 0x4000 (crt0 is linked first).  It runs with interrupts off and
  restores the interrupt state on exit.
- **Writes go to a RAM overlay.**  Flash cannot be rewritten sector by sector.  A written sector goes to a slot in RAM
  pages 2-5 (127 sectors); a table holds the sector number of each slot.  A sector in the overlay is read from there,
  otherwise from flash.  Slot 0 is not used, so that slot number 0 never means "none".
- **C statics must stay below 0x8400.**  The scheduler's control blocks are fixed there, so the overlay table is put in
  the free area 0x8C68-0x8D67.
- **The LCD in the 6-bit mode.**  One data byte is 6 pixels of a row.  The vertical counter auto-increments, so a
  character is a Y/X setup and 8 data bytes.  Scrolling moves the display start line Z by 8.

## Running it

- z80e is not in this repository.  Build it first (`tools/README.md`): it needs `scas` and `libreadline-dev`.
- Apply `tools/z80e-tizix.patch`: z80e prints the link TX bytes with `printf`; the patch adds a hook
  `z80e_link_tx_hook` in its place and removes the debug output of `link.c`.
- Build the frontend: `gcc -O2 -o tizsim tizsim.c -I<z80e>/libz80e/include -L<z80e>/frontends/libz80e/bin -lz80e`.
- `printf 'ls /bin\r' | tizsim rom.bin` feeds lines and prints the output.  Lines end with CR.
- `tizsim` options: `-s N` stops after N seconds of emulated time; `-r` runs in real time (about 6MHz), for interactive
  use; `-l f` writes the LCD (96x64, '#' = dark) to `f` at exit.  Without `-s` it runs until stdin ends and the output
  has been quiet for 1 s.
- The test looks for `tizsim` in `TIZSIM` (a default path is set in the test).  It sends the commands through the link
  assist and checks the output.

## Open issues

Provisional (check on real hardware):
- Running on a real calculator: not tried.  The ports and the timer are as z80e emulates them.

Known:
- The overlay is in RAM, so files written are lost at power off.

Not done: the keypad (no input from the calculator's keys), keeping the overlay in flash.
