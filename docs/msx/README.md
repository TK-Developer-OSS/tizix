# MSX2 (arch/msx/msx2-64kb-2dd)

tizix on an MSX2: Z80, 64KB RAM, a 3.5" 2DD floppy (720KB, FAT12) with the machine's own disk ROM, 80-column text.
It runs on openMSX with the C-BIOS ROMs and our own stand-in disk ROM: FAT12 read/write, `vi`, `date`, pipes and
background jobs.  There is no automated regression test for this port.  It has never run on a real machine.

`arch/msx/` is a family: `DEVICE` picks the machine class, and `msx2-64kb-2dd` (the default) is the only one so far.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Disk | `make ARCH=msx` → `msx2-64kb-2dd/disks/tizix.dsk` | One 720KB FAT12 volume (80 tracks x 2 sides x 9 sectors of 512B).  Its 66 reserved sectors hold the boot sector (0), `s2` (1) and the kernel (2-65); `mkdisk.py` lays them over the image that `mkfs.fat` made. |
| Boot sector | `boot.s` | The disk ROM reads it to 0xC000 and calls 0xC01E.  It reads `s2` to 0x8000 with DSKIO and jumps there.  The BPB that `mkfs.fat` wrote is kept. |
| Second stage | `s2.s` | Copies the disk trampoline to 0x8C78, sets up SCREEN 0 at 80 columns through the BIOS, copies the RP-5C01 clock registers to 0x83CB, reads the kernel in 8KB pieces to 0xA000 and copies each down to 0x0100 with pages 0 and 1 in RAM. |
| Disk trampoline | `tramp.s`, `../dskio.inc` | At 0x8C78 in page 2.  For each DSKIO call it switches page 0 to the BIOS and page 1 to the disk ROM, calls DSKIO on its own stack, and switches back to RAM. |
| Kernel start | `crt0.s` | Copies the fixed vectors to 0x0038-0x006C, clears the VRAM cache tags (`dc_init`), leaves block 7 alone, then the shared Z80 start-up. |
| Console | `console.c` | Writes the SCREEN 0 name table through the VDP ports; `ESC [ H / J / K`.  Keys: the matrix (row select at port 0xAA, read at 0xA9), scanned from the vblank interrupt. |
| Disk I/O | `diskio.c` | FatFs sectors are the disk's 512B logical sectors.  Up to 16 sectors (8KB) per DSKIO call.  A sector cache in spare VRAM (below).  `/dev/fda` and `/dev/fdb` both reach the one disk. |
| Timer | `crt0.s` | The VDP vblank at 60Hz (`TICK_HZ=60`); reading the VDP status port 0x99 acknowledges it. |
| Clock | `user/hwclock.c` | `/etc/rc` runs `hwclock`, which sets the time from the clock registers that `s2` saved.  It does nothing without the `RT` marker. |
| Emulator files | `emu/` | `diskrom.s` + `loader.s`: a stand-in disk ROM for openMSX (C-BIOS cannot boot from disk).  `tizix_msx2.xml.in`: an MSX2 with C-BIOS, 64KB RAM in slot 3-2, a WD2793 and one drive in slot 3-1.  `run.tcl`: window scale 3. |

Memory map:

| Address | Use |
| --- | --- |
| 0x0038-0x006C | Fixed vectors (the same as the other Z80 ports) |
| 0x0100-0x7FFF | Kernel (254 x 128B loaded) |
| 0x8000-0x8FFF | Block 0: kernel RAM; `s2` runs here at boot |
| 0x83CB | Saved clock registers (`R`, `T`, then the nibbles) |
| 0x8C68-0x8C6F | Trampoline parameters: op, count, buffer, sector, result, saved SP |
| 0x8C78-0x8D57 | Trampoline code (at most 224 bytes); its stack grows down from 0x8E00 |
| 0x9000-0xEFFF | DRIVER and process blocks |
| 0xF000-0xFFFF | Block 7: BIOS and disk ROM work area; not touched |

VRAM (128KB machines): 0x07000 cache tags, 0x08000-0x1FFFF 192 cached sectors.

## Implementation notes

- **Only 256 bytes of the boot sector are safe.**  On a real disk ROM (WebMSX's MSX2J) the rest of the sector was zeros
  or overwritten by the disk ROM's stack.  So the boot sector only loads `s2`, and `mkdisk.py` refuses boot code past 0xC0FE.
- **Why a second stage at 0x8000.**  The boot sector sits in page 3 and cannot switch that page's sub-slot.  `s2` runs
  in page 2, which is never switched, so its code and stack stay visible while pages 0 and 1 change.
- **The kernel keeps all 64KB.**  Pages 0 and 1 are RAM except during a DSKIO call.  The trampoline lives in a gap of
  block 0, outside the kernel image.  DSKIO buffers must be at 0x8000 or above; every tizix buffer is.
- **A sector cache in VRAM.**  The disk ROM keeps interrupts off for a whole DSKIO call (0.2-0.3 s even for one
  sector), so a key pressed and released then is never seen.  A command load is 8-10 such calls.  SCREEN 0 leaves
  about 96KB of a 128KB VRAM unused; 192 slots (slot = sector % 192) keep recently read sectors, write-through.
  A hit is copied from VRAM in a few milliseconds.  With 64KB of VRAM (BIOS MODE 0xFAFC bit 2 clear) the cache is off.
- **VDP timing.**  Two VRAM accesses need about 29 T-states between them while the screen is on; openMSX with
  `too_fast_vram_access=real` dropped the first of two `out`s 16 T-states apart.  R#14 is set back to 0 afterwards.
- **Interrupts off around each VDP address setup.**  The vblank ISR reads the status port, which resets the VDP
  address latch.  Scrolling is done in assembly, a cell at a time, letting interrupts in between rows; the older C
  version held them off for about 40 ms at a time and lost keys.
- **`vi`'s `:` line is read by resident code**, so nothing loads from disk between `:` and Enter.  Shell history is
  built out on this port (`-DNO_HISTORY`).
- **Cursor keys become `ESC [ A-D`**, which `vi` and the shell read.

## Running it

- Build: `make ARCH=msx` (SDCC 4.5.0).  `DEVICE=msx2-64kb-2dd` is the default.
- Run: `make ARCH=msx run`.  It builds the stand-in disk ROM and the machine file in `build/arch/msx/emu`, installs the
  machine as `~/.openMSX/share/machines/tizix_msx2.xml`, and starts
  `openmsx -machine tizix_msx2 -script emu/run.tcl -diska disks/tizix.dsk`.
- openMSX needs the C-BIOS ROMs (`cbios_main_msx2.rom`, `cbios_logo_msx2.rom`, `cbios_sub.rom`).  No commercial ROM is used.
- Real machine: write `disks/tizix.dsk` to a 2DD floppy, or use a floppy emulator.  The machine needs a disk interface
  of its own; a machine whose disk ROM is on an external FDD cartridge would be a separate `DEVICE` (not supported yet).
- Keys (US layout): STOP = Ctrl+C, BS = backspace, the arrows = cursor keys.
- Reboot after changing floppies: the cache does not notice a swap and would serve the old disk's sectors.

## Open issues

Provisional (check on a real machine):
- The slot switching and the DSKIO calls through a real disk ROM.  The `dskio.inc` facts come from the MSX
  Technical Data Book and were to be checked on openMSX.
- The key matrix layout (US layout is assumed).

Known:
- A 50Hz machine runs the clock 17% slow (`TICK_HZ` is 60).
- The vblank ticks during a DSKIO call are lost; the time is meant to be corrected from the RP-5C01.
- Without 128KB of VRAM, keys are dropped during disk access.
- The header of `msx2-64kb-2dd/Makefile` still says the port has not run on an emulator.

Not done: a visible cursor, key repeat, kana, the function keys, an automated test, MSX1 (later), turboR's R800
(not a target).
