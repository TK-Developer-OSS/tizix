# Nintendo Game Boy, MBC3 cartridge (arch/z80-gb/mbc3a)

tizix on a Game Boy (DMG, or a CGB in DMG mode): Sharp SM83 4.19MHz, 8KB work RAM, a 160x144 screen (20x18 text), no keyboard.
The cartridge is the MouseBiteLabs MBC3 Type A board: 2MB M29F160 flash, 32KB battery-backed SRAM, the MBC3 clock.
It runs on MAME (`gameboy`) to the shell with our own boot ROM; `python3 python/test_z80_gb.py` is the regression test (29 checks).
It has never run on a real Game Boy or cartridge, the flash writes included.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Image | `make ARCH=z80-gb` → `tizix.gb` | The kernel, FatFs, the FAT12 disk and one ROM bank per command, padded to 2MB. `DEVICE=mbc3a` is the default (`mcp3a` is accepted as another spelling). |
| Boot ROM | `tools/bootrom.s` | MAME's `gameboy` wants `dmg_boot.bin`. Ours only turns the LCD on, sets the registers as after the DMG boot, unmaps itself and runs into 0x0100. Make puts it on the rompath `build/arch/z80-gb/mbc3a/mame`. |
| Kernel start | `crt0.s` | Vectors, the header, the kernel entry points for the commands (0x0150) and `drv_tbl` (0x0180). The scheduler of `arch/common-z80/crt0-sched.inc` rewritten for the SM83. |
| Console | `console.c` | 20x18 text on the background layer, a soft keyboard on the window layer. VRAM is written only in VBlank. |
| Disk | `diskio.c`, `flash.s` | The cartridge flash itself, FAT12, kept as a log of sectors. `gb_flash` programs, erases and copies the flash from work RAM. |
| FatFs | `tools/ffbank.py`, `ffbank.s` | FatFs with writing, split over ROM banks 2 and 3, called through stubs in bank 0. |
| Timer | `crt0.s` | The timer: 16384Hz / 164 = 99.9Hz (TMA, TAC). `TICK_HZ=100`. It runs the scheduler. |
| Clock | `rtc.c`, `user/hwclock.c` | The MBC3 clock, through `drv_tbl` 49. |
| Commands | `user/`, `tzc/`, `tools/ihx2xip.py`, `tools/mkxrom.py` | `sh` is an SDCC image in its SRAM block. The coreutils and `vi` are built by tzcc to run straight from a ROM bank each. |
| Tools | `tools/run.py`, `tools/run.lua`, `tools/flash.lua` | Run on MAME, type on the soft keyboard, and play the flash chip. |

Memory map:

| Range | Use |
| --- | --- |
| 0x0000-0x01FF | Vectors, header, the kernel entry points (0x0150) and `drv_tbl` (0x0180) |
| 0x0200-0x7FFF | The kernel: ROM bank 0 + bank 1 |
| 0x4000-0x7FFF | Bank 1 (kernel), FatFs (banks 2, 3) or a command's bank; the disk banks are mapped only by `gb_romread` / `gb_flash`, interrupts off |
| 0x8000-0x9FFF | VRAM: font tiles, the console (BG map), the soft keyboard (window map) |
| 0xA000-0xBFFF | SRAM, 8KB x 4 banks = blocks 1-4, one process each, all linked at 0xA000 |
| 0xC000-0xDFFF | WRAM: C statics, the stacks of blocks 1-4 (below 0xD300), the block0 work area moved up by 0x5000 (`src/kmem.h`), the kernel stack (to 0xE000) |

ROM banks (`tools/checkmap.py` checks each one after the link):

| Bank | Use |
| --- | --- |
| 0 | Start-up, `__kdrv` / `__kcall`, the flash and disk layers, `gblib`, the FatFs stubs, the kernel's constants |
| 1 | The kernel C: the common `src/`, the console |
| 2, 3 | FatFs with writing, split in two |
| 4 .. 4+DISK_BANKS-1 | The disk: (DISK_NLOG + 2) x 64KB |
| then | One bank per command run from ROM |

## Implementation notes

- **Every stack is in work RAM.**  The mapped SRAM bank is part of every context.  So the kernel can map another block
  for a moment (loading a command, the pipe buffer) under a running process.
- **FatFs split over two banks.**  FatFs with writing does not fit in one 16KB bank.  `tools/ffbank.py` splits SDCC's
  `ff.asm`: bank 2 has open / read / write / lseek / sync / close / getfree, bank 3 the rest.  Small shared helpers are in
  both banks.  The kernel calls a stub in bank 0 that maps the bank.  The four calls from bank 2 into bank 3 also go
  through stubs.  The return address is kept in a table per process.  The script stops if a bank would jump across banks.
- **The disk is a log on the flash.**  The M29F160 is erased only in 64KB sectors.  The disk is DISK_NLOG parts of 127
  sectors (8 x 127 = 486KB by default), one log sector of 127 slots and one erased spare.  A write programs the next slot,
  then its table entry, so it is in the flash when `disk_write` returns.  When the log is full, each part with slots is
  rebuilt into the spare and the old part erased, then the log is erased.
- **Power cuts are cleaned up at boot.**  Part headers hold a generation and a state.  A part being filled or marked old
  is erased; of two valid parts the later generation wins; a slot written without its table entry is skipped.
- **Flash code runs from work RAM.**  The chip gives status instead of code while it works.  So `gb_flash` is copied into
  work RAM and runs there with interrupts off (AMD command cycles, DQ7 polling with a timeout).  `diskio.c` writes 64
  bytes at a time so the VBlank (the pad, the soft keyboard) is not missed.
- **VRAM only in VBlank.**  `con_putc` never touches VRAM: it queues (address, tile) pairs, and the VBlank interrupt
  writes at most 40 a frame.  The background map is a ring of 32 rows; scrolling only moves SCY.  Letters went missing
  when VRAM was written while the LCD was drawing.
- **Commands run from ROM.**  Each command has its own ROM bank after the disk, linked at 0x4000.  Its SRAM block holds
  only what changes: variables, strings, and the free room `vi` uses for its text.  `/bin/NAME` is a 0x20 header ('X',
  the bank) and the initial data.  The data is reached from BC, so only the data part is position independent.
- **The kernel is mapped back on every entry.**  The kernel C is in bank 1 at 0x4000 too, so every way into the kernel
  maps bank 1 and back.  The timer and yield frames carry the two bank numbers.
- **The clock counts days, not a date.**  `hwclock -s` starts the MBC3 clock from zero, and the Unix time of that zero is
  kept at 0xBFF0 in SRAM bank 0.  After 256 days it is moved up.
- **The soft keyboard.**  d-pad moves the arrow, A types, B is backspace, START is Enter, SELECT shows or hides the
  keyboard.  Pages `abc` / `ABC` / `#@!`, plus SPC, ^C and ESC.  The key typed blinks twice; the inverted letters are
  made from the font at start into free tiles 0xA0-0xFE.

## Running it

- `make ARCH=z80-gb run` (or `make run` in `arch/z80-gb/mbc3a`) opens it on MAME.
- Keys (`tools/ctrlr/tizixgb.cfg`, passed as `-ctrlr tizixgb`): the arrows = d-pad, A = button A, S or Backspace = B,
  Enter = START, Right Shift = SELECT.  MAME's own defaults (Left Alt / Left Ctrl / 1 / 5) are not used, as the desktop
  may take Left Alt.
- **Switch off the input method.**  IBus / Mozc and the like can swallow the letter keys that stand for A and B.  Use
  the plain keyboard while you play.
- `python3 tools/run.py tizix.gb --headless --type "ls /bin" --type "free"` runs with no window and types on the soft
  keyboard.  `--transcript` prints all the console was given, `--shot DIR` saves a PNG, `--flash-out FILE` keeps what
  was written to the flash (booting FILE boots the disk as it was left).
- MAME has no flash chip for `gameboy`; `tools/flash.lua` plays one by watching the writes for AMD commands.
- `tools/run.lua` reads only work RAM while MAME runs.  Reading the LCD registers or VRAM from Lua could hang the
  emulation, so the screen is read once at the end.
- `tools/readflashdisk.py ROM 8 OUT` takes the FAT image back out of a ROM, for `fsck.fat -n` or mtools.
- MAME warns that the boot ROM checksum is not the expected one; it runs it anyway.
- The header logo is left out by default.  A real Game Boy refuses to start without it; `LOGO=1` lets makebin copy it.
- On MAME the clock is kept in `~/.mame/nvram/gameboy/tizix/`, but does not run while MAME is not running.

## Open issues

Provisional (check on real hardware):
- Nothing was tried on a real Game Boy or cartridge, the flash writes included.
- Checked on MAME only: write and read back, cp / mv / rm / mkdir, `vi :wq`, files after a reboot, 60 files written (the
  log full three times, `fsck.fat` clean), and the power cut cases made by hand.

Known:
- On the real chip an erase takes about a second with interrupts off (by the data sheet), so a key pressed then can be lost.
- Four processes at most: one 8KB SRAM bank each.
- A command must fit in 8KB minus 0x140 (argv).

Not done: `sh` stays an SDCC image in its block; several commands in one SRAM bank (work RAM has no room for more
stacks).  The link port as a serial line is listed as a milestone; its state is not given in the sources.
