# x86 real mode, 8088 and later (arch/x86-ia16)

tizix on a PC with a BIOS, in 16-bit real mode: an 8088 or later, 128KB of RAM or more, a floppy, hard disk or SD card
read through INT 13h, the CGA/VGA text screen with a PC/XT or PS/2 keyboard, and COM1 when the machine has one.
It runs on QEMU, and on an IBM PC 5150 (8088, 256KB, CGA, 360KB floppy) emulated by PCjs in the browser.
`tools/test_interactive.py` is the regression suite on QEMU (floppy and IDE-disk boot); the commits record FAIL 0.
On real hardware it has run on a ThinkPad R40 from a USB floppy drive.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Build | `make ARCH=x86-ia16` → `disk/floppy_tz.img` | The default is the tzcc kernel with the resident DRIVER (`Makefile.tz`, objects in `obj/tz`). `GCC=1` builds the older ia16-gcc kernel into `disk/floppy.img`. `FDD=pcxt` makes a 360KB 5.25" image instead of 1.44MB. |
| Disk layout | `Makefile` | LBA 0 = stage1, LBA 1-8 = stage2, LBA 9 on = the kernel, then the FAT12 volume (160 reserved sectors). The image is a plain FAT12 volume with no partition table. |
| Boot sector | `stage1.s` | Keeps the BPB written by `mkfs.fat`; only the code part is replaced.  Reads stage2 (8 sectors) to 0x8000: CHS for drive 0x00, the INT 13h extensions (AH=42h) for 0x80 and up. |
| Loader | `stage2.s` | Moves itself to the last 4KB of conventional memory, stores the boot drive and the memory sizes (INT 12h, INT 15h 88h / E801h) at 0000:0510-0519, loads the kernel to physical 0x1000 one sector at a time, jumps to it. |
| Kernel start | `crt0.s` | Sets the segments and the stack, hooks INT 08h (timer) and INT 80h (system calls), the PIT at 100Hz, clears bss, calls `kmain`. |
| Kernel C | `tz/*.c`, `tz/glue.S` | Compiled by tzcc (`--march=ia16`); ia16-gcc is only the preprocessor, assembler and linker. The shared FatFs stack (`src/ff.c` and friends) is still ia16-gcc code, reached through `tz/fsif.c` and trampolines in `glue.S`. |
| Console | `tz/console.c` | Output to the text screen (written directly) and to COM1 if a 16550 answers at boot. Input from the keyboard or COM1. ANSI escapes are interpreted, so `vi` works on the screen. |
| Keyboard | `tz/console.c`, `tz/glue.S` | AT class: the 8042 is polled, JIS layout. PC/XT (BIOS model byte FFh, FEh or FBh): IRQ1 fills a 32-byte ring from the 8255, US 83-key layout. |
| Disk | `bios13.s`, `diskio.c`, `dev_fda.c` | BIOS INT 13h, one sector at a time. |
| DRIVER | `tz/drv16.c`, `tz/drv16e.S`, `tz/drvtty.S` | `/bin/driver.bin`, loaded at boot and kept resident: the stdio and string functions every command shares, as `DRIVER.BIN` on the Z80. It also owns COM2 (receive interrupt, 1KB ring, RTS, one opener at a time). |
| Commands | `user/`, `user/drvc.S` | Built with ia16-gcc. Each command links only stubs into the DRIVER's table (`user/drvtab.h`), not a whole C library. Loaded at `pseg:0100`, arguments at `pseg:0080`. |

Memory map (tz build, from `BOOTMAP.md`):

| Physical | Use |
| --- | --- |
| 0x0000-0x04FF | Interrupt vectors, BIOS data area |
| 0x0510-0x0519 | Boot drive and memory sizes from stage2 |
| 0x0600-0x0FFF | Kernel stack (segment 0, SP from 0x1000 down) |
| 0x1000- | Kernel (KSEG 0x0100): text, data, bss |
| Next 4KB boundary - end of RAM | Pool of 4KB blocks: processes, the DRIVER, pipe buffers. The places stage1 and stage2 ran from become pool too. |

## Implementation notes

- **The kernel's C is compiled by tzcc, because ia16-gcc assumes SS = DS.**  With ia16-gcc a system call had to
  switch to a per-slot stack inside the kernel segment (24 x 1KB). The tzcc kernel runs system calls on the caller's
  own stack (`SC_PSTACK=1`) with only DS switched to the kernel.
- **FatFs stays ia16-gcc code, behind one stack.**  `fs_tramp` in `tz/glue.S` switches to a 1280-byte file system stack
  for each call into FatFs. While it is in use, the timer only counts ticks and does not switch tasks. So the file
  system and the BIOS disk calls are never re-entered.
- **Memory is a pool of 4KB blocks.**  A command takes as many blocks as its image, bss and stack need. The number of
  blocks and process slots (up to 24) follows the memory the BIOS reports; `free` shows both. Memory above 1MB is
  reported but not used.
- **The loader gets out of the way.**  stage2 first copies itself to the last 4KB of RAM, as early Linux's boot sector
  does, so the kernel can be loaded at physical 0x1000 over the place stage1 and stage2 started from.
- **8086-only assembly.**  `crt0.s` and `tz/drvtty.S` start with `.arch i8086,jumps`. A long conditional jump would
  otherwise be emitted in its 386 form (`0F 8x`), which an 8088 runs as `POP CS`. QEMU runs 386 instructions, so its
  tests do not catch this.
- **The PC/XT keyboard needs an interrupt.**  It sends the next scan code without waiting for an acknowledge, so
  polling lost keys while a background process held the CPU. On a PC/XT, IRQ1 fills a ring; the 8042 path is unchanged.
- **No BIOS for the screen and keyboard.**  INT 10h and INT 16h can enable interrupts inside, and a task switch in the
  middle of a system call hung the kernel. The screen is written directly and the keyboard read from its ports.
- **Assembly routines must save ES and DS.**  ia16-gcc keeps pointers in them across calls; `bios13.s` once returned
  with ES changed, and a later write went into the kernel's code.
- **A software memory cap for tests.**  QEMU cannot go below 1MB, so `MEMCAP_KB=N` makes stage2 and the kernel report
  at most N KB. With the low blocks reused, 128KB gives 15 blocks and 5 slots; the shell and pipes work.
- **tzcc has rules of its own.**  `tz/README.md` lists them: 16-bit compares and divides are signed, `*p` is always one
  byte, initialized globals are dropped, no 32-bit type, `static` is ignored.

## Running it

- Toolchain: ia16-elf-gcc 6.3.0 with binutils, tzcc (built from `tzcc/`), mtools, dosfstools, `qemu-system-i386`.
- `make ARCH=x86-ia16 clean all run` builds and runs it on QEMU, console on the terminal through COM1.
  Ctrl-] quits QEMU; Ctrl-C goes to the guest.
- `tz/check.sh` builds the tzcc kernel and checks that it boots to the prompt. `MEMCAP_KB=192 TZ_QEMU_M=1 tz/check.sh`
  does the same with a memory cap.
- The regression suite: `TIZIX_IMG=disk/floppy_tz.img python3 tools/test_interactive.py` (without `TIZIX_IMG` it
  takes `disk/floppy.img`, the `GCC=1` image). `TIZIX_BOOT=hdd` boots the image as an IDE disk. `tools/run_loop.py`
  repeats the session 10 times.
- Other tests: `tools/test_bios_kbd.py` (keys through the QEMU monitor, the 8042 path), `tz/ttytest.py IMAGE` (the
  DRIVER's COM2), `tools/test_net.py` (ESP-AT on COM2 through `python/at_modem.py`).
- `tz/session.py IMG CMD...` sends shell commands and prints the transcript; `tz/screen.py IMG KEY...` prints the
  text screen.
- Real media: `dd` the image to a USB floppy drive (or an SD card / USB stick, with the image at its start and no
  partition table) and boot a BIOS PC from it. UEFI-only machines cannot boot it.
- `make FDD=pcxt` builds the 360KB image for a PC/XT. It leaves out the network commands. The browser demo in
  `web/ibm-pc-xt/` runs such an image in PCjs with GLaBIOS.

## Open issues

Provisional (check first on a real machine):
- The kernel replaces the BIOS timer handler and does not call it. The BIOS tick count and the floppy motor-off timer
  then do not advance; `KERNEL-DIET.md` suspects that a real floppy motor may not stop. Not checked.
- Booting from a hard disk or an SD card has run only as an IDE disk on QEMU.
- The JIS and PC/XT key layouts: the symbol keys need checking by hand on each machine.

Known:
- `free` reports memory above 1MB, but a real-mode program cannot reach it (see `x86-i386-unreal` for that).
- The networking is experimental: `netpoc` does ARP and ping with an NE2000 on QEMU. The network commands are left
  out of the image unless `NETCMDS=1`.

Not done: a TCP/IP stack of its own for `curl`, `nc` and `dig`; INT 13h AH=08h, so one image cannot tell 1.44MB from
360KB; the real date from the RTC (INT 1Ah); the E820 memory map; machines with only 64KB (see `x86-ia16tiny`).
