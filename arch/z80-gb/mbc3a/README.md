# arch/z80-gb/mbc3a

tizix for the Game Boy (DMG, and a CGB in DMG mode). The CPU is the Sharp SM83, a relative of the Z80
without IX/IY, the shadow registers, block instructions or IN/OUT. C is compiled with SDCC (`-msm83`).

## Cartridge

The target is a real cartridge: the MouseBiteLabs **Game Boy MBC3 Type A** board
([Game-Boy-Cartridges](https://github.com/MouseBiteLabs/Game-Boy-Cartridges), CC BY-SA 4.0), built as is.
It carries an M29F160 flash (2MB, 5V), 32KB of battery backed SRAM and the real time clock of the MBC3.
The MBC3A and the case come from a donor cartridge (a Japanese Pokémon Gold or Silver).

| Range | Use |
|---|---|
| 0x0000-0x01FF | vectors, header, the kernel entry points for the commands (0x0150) and `drv_tbl` (0x0180) |
| 0x0200-0x7FFF | the kernel: the common `src/` and the DRIVER (`user/driver.c`), ROM bank 0 + bank 1 |
| 0x4000-0x7FFF | bank 1 (kernel), FatFs (banks 2, 3) or a command's bank; the disk (banks 4..) is mapped only by `gb_romread` / `gb_flash`, interrupts off |
| 0x8000-0x9FFF | VRAM: font tiles, the console (BG map) and the soft keyboard (window map) |
| 0xA000-0xBFFF | SRAM, 8KB x 4 banks = blocks 1..4, one process each, all linked at 0xA000 |
| 0xC000-0xDFFF | WRAM: C statics, the stacks of blocks 1..4 (below 0xD300), the z80 block0 work area moved up by 0x5000 (`src/kmem.h`), the kernel stack (to 0xE000) |

The scheduler (timer interrupt, 100 Hz) maps the SRAM bank of the block it switches to; the mapped bank is part
of every context, and every stack is in WRAM, so the kernel may map another block for a moment (loading a command,
the pipe buffer).

ROM banks (`tools/checkmap.py` checks each one after the link):

| Bank | Use |
|---|---|
| 0 | start-up, `__kdrv` / `__kcall`, the flash and disk layers (`flash.s`, `diskio.c`), `gblib`, the FatFs stubs (`ffbank.s`), the kernel's constants (`--constseg KCONST`) |
| 1 | the kernel C (`--codeseg CODE1`): the common `src/`, the console |
| 2, 3 | FatFs with writing (`FF_FS_READONLY 0`), split in two (below) |
| 4 .. 4+DISK_BANKS-1 | the disk: (DISK_NLOG + 2) x 64KB (below) |
| then | one bank per command run from ROM; the image is padded to 2MB |

FatFs does not fit in one bank with writing. `tools/ffbank.py` splits the SDCC output `ff.asm` in two: bank 2 has
f_open / f_read / f_write / f_lseek / f_sync / f_close / f_getfree, bank 3 the rest (mount, directories, mkdir,
unlink, rename, ...), the small helpers both use are in both banks, the data is shared. The kernel calls `f_x`, a stub in
bank 0 (`ffstub.s`) that maps the bank and calls `ffa_f_x` / `ffb_f_x`; the four calls from bank 2 into bank 3
(`dir_register`, `follow_path`, `mount_volume`, `remove_chain`) go through a stub too. The return address is kept in a
table per process (`ff_rk`, `ff_rx` in `ffbank.s`), the arguments stay on the stack. The script stops when a bank
would jump or take an address across banks.

## Disk

The disk is the cartridge flash itself (M29F160: erased by 64KB sectors, programmed by byte, 0 bits only), FAT12,
DISK_NLOG x 127 sectors (8 x 127 = 486KB by default). `diskio.c` keeps it as a log:

- DISK_NLOG parts of 64KB, 127 disk sectors each and a header in the last 512 bytes (`'T' 'F'`, the part, a
  generation, a state); one log sector of 127 slots, its table (part, place of each slot) in its last 512 bytes and in
  RAM (254 bytes); one erased spare.
- A sector write programs the next slot of the log, then its table entry: it is in the flash when `disk_write` returns
  (a sync has nothing to do). A read takes the latest slot of that sector, else the part.
- When the log is full, each part that has slots in it is copied into the spare with the slots over it, the new one is
  marked valid, the old one marked old and erased (the next spare), then the log is erased. One erase per part touched
  and one for the log, once per 127 sector writes.
- At start (`disk_initialize`) the headers decide: a part being filled or marked old is erased (the power went off),
  of two valid ones the later generation is kept, a slot written without its entry is skipped.

`gb_flash(op, bank, off, src, n, sbank)` (`flash.s`) programs from RAM (op 0), erases a 64KB sector (op 1) or copies
from flash to flash (op 2). The chip gives status instead of code while it works, so the routine is copied into the
work RAM and runs there with the interrupts off (AMD command cycles through the 0x4000 window, DQ7 polling with a
timeout, reset, the caller's bank `HB_ROM` mapped again). `diskio.c` gives it 64 bytes at a time so the VBlank (the pad
and the soft keyboard) is not missed; an erase keeps the interrupts off for its whole time (about a second on the chip,
by the data sheet).

`tools/mkflashdisk.py` lays the FAT image out this way (the free clusters 0xFF); `tools/readflashdisk.py ROM 8 OUT`
takes the FAT image back out of a ROM (`run.py --flash-out`, or a dump) for `fsck.fat -n` / mtools.

On MAME, `tools/flash.lua` plays the flash (MAME's gameboy driver has a ROM only): it watches the writes for the AMD
commands and changes the ROM region. `run.py --flash-out FILE` writes the ROM to FILE when MAME stops; booting FILE
boots the disk as it was left. Checked on MAME: write and read back, cp / mv / rm / mkdir, vi `:wq`, the files after a
reboot, 60 files written (the log full three times, the parts rebuilt into the spare in turn; `fsck.fat` clean),
and the power cut cases above made by hand (a part half filled, two valid parts, a slot without its entry).
**Flash writes are not tried on real hardware.**

## Console

There is no keyboard. The console is a 20 x 18 text screen and a soft keyboard drawn on the window layer,
in the spirit of the name entry screens of old RPGs (our own layout):

- d-pad: move the arrow, A: type the key, B: backspace, START: Enter, SELECT: show / hide the keyboard
- pages `abc` / `ABC` / `#@!` (the last function key cycles them), plus SPC, ^C and ESC
- the key typed blinks twice inverted (about 0.17 s; the whole label for SPC / ^C / ESC / the page key). The
  inverted letters are made from the font by `con_init` into the free tiles 0xA0-0xFE (no ROM); `KF_N` and
  `kf_tick` in `console.c` set the timing

VRAM is only written during VBlank: output is queued and the VBlank interrupt writes it, scrolling moves SCY.

## Running

    make ARCH=z80-gb DEVICE=mbc3a         # from the top: builds arch/z80-gb/mbc3a/tizix.gb
    make ARCH=z80-gb DEVICE=mbc3a clean all run
    make run                              # in this directory: opens it on MAME (gameboy)
    python3 tools/run.py tizix.gb --headless --type "ls /bin" --type "free"
    python3 python/test_z80_gb.py         # the regression test (types commands, checks the transcript)

MAME's gameboy driver needs a boot ROM (dmg_boot.bin). Nintendo's is not used: `tools/bootrom.s` is ours (it only
turns the LCD on, sets the registers as after the DMG boot, unmaps itself and runs on into 0x0100); make puts it on
the rompath `build/arch/z80-gb/mbc3a/mame`. MAME warns that its checksum is not the expected one and runs it. The
header logo is left out by default (`LOGO=1` lets makebin copy it; a real Game Boy refuses to start without it).

`tools/run.lua` reads only the work RAM while MAME runs (the console's transcript) and finds the prompt at its end:
reading the LCD registers or VRAM from Lua (0xFF40, 0xFF41, 0x9800) could hang the emulation at some moments. The
screen is read once, when the run is over (`=== screen ===`).

## Commands

Built with SDCC for the SM83 (`--sdcccall 0`, as the kernel), linked at 0xA000 (`user/crt0cmd.s`; unlike the z80
commands the data is initialised, so statics work). `sh` uses `user/stdio.h` (drv_tbl macros); the coreutils are
written against tzcc's `tizix.h` and are built from a copy next to `user/inc/` with `libgbu.lib` (`gbtramp.s`: the
drv_tbl trampolines, `gbrt.c`: prs / prnum / ctype / ...). A command must fit in 8KB minus 0x140 (argv).

## Commands from ROM (tzcc --tizix-user-sm83 --sm83-xip)

The coreutils and `vi` (everything but `sh`, `hwclock` and the scratch commands) run from ROM, as on a machine with
a ROM disk: each command has a ROM bank of its own after the disk (bank 4 + DISK_BANKS + n, linked at 0x4000,
`tools/ihx2xip.py`, `tools/mkxrom.py`), and the 8KB SRAM block of its process holds only what changes: variables, strings
(the kernel reads them, so they are in RAM) and the free room that `getxbase()` / `getxsize()` (tzc/tzxb.s) give to
vi for its text. The file in the FAT image (/bin/NAME) is a 0x20 header ('X', the bank at 0x14) and the initial data;
kexec loads it into the block and starts the process in the bank. Code addresses are absolute; the data is reached from
BC (the base of the data, kept in HRAM for the kernel calls, `___ldw` / `___stw` / `___stb` in bank 0). Only the part
that can move in a block (the data) is position independent: it is addressed from BC, so a block can be shared later.

The kernel C is in ROM bank 1, mapped at 0x4000 too: every way into the kernel maps bank 1 and back
(`__kdrv` / `__kcall`, the timer and KYIELD frames carry the two bank numbers `HB_CRB` / `HB_ROM`, the VBlank
wrapper `__vbl`). `tzc/crt0_xip.s` is the start; the runtime is one object per function (`tzc/split.py`).
The console understands ESC [ K, ESC [ r ; c H and ESC [ 2 J for vi (11 text rows, 19 columns).
The position independent variant (code in the block too, everything from BC) still exists in tzcc (without
`--sm83-xip`) and is described in `doc/tzcc-sm83.md`.

`flashtst` erases and programs bank 96, beyond the image (the image ends at bank 75 now).

Not done: `sh` stays an SDCC image in the block (its place is fixed anyway); several commands in one SRAM bank (the work
RAM has no room for more stacks).

## Clock

`hwclock` (`user/hwclock.c`, this cartridge's own) uses the MBC3 clock: `hwclock -s YYYYMMDDhhmm[ss]` sets the
system time and the clock (UTC), `hwclock -w` sets the clock from the system time, `hwclock` (run by `/etc/rc` at
boot) sets the system time from the clock. The MBC3 counts days, not a date, so it is started from zero when set
and the Unix time of that zero is kept in the last bytes of SRAM bank 0 (0xBFF0, never used by a process); after
256 days it is moved up. The kernel side is drv_tbl 49 (`rtc.c`, `crt0.s` gb_rtc_io: the RTC registers replace
the SRAM at 0xA000 meanwhile). On MAME the clock is kept in `~/.mame/nvram/gameboy/tizix/` but does not run
while MAME is not running.

## Milestones

1. Console and soft keyboard — done
2. The common kernel (`src/`) on SM83: kernel data in WRAM, process slots = SRAM banks, the timer interrupt
   for the scheduler, a FAT disk in the cartridge flash, written as a log (`diskio.c`) — done (on MAME)
3. Commands built with SDCC for SM83 (linked at 0xA000) and the shell — done (sh, 30 coreutils and 9 small test commands, pipes, background jobs)
4. RTC (`hwclock`, `date`) — done; the link port as a serial line (bridge: an Arduino Nano writer/adapter, see task #390)
