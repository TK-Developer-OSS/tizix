# x86 PC in unreal mode, 386 and later (arch/x86-i386-unreal)

tizix on a BIOS PC with a 386 or later and 4MB of memory or more, in unreal mode: real mode whose data segments can
reach all of the first 4GB. It boots from a 1.44MB floppy; the console is the text screen, the PS/2 keyboard and COM1.
It runs on QEMU with 128MB. The same regression suite runs on QEMU and, over a serial cable, on the real machine.
The real-hardware bench is a Dell PowerEdge T105 (2GB) booted from a USB floppy drive.

## Structure

It grew out of `x86-ia16` (see [../x86-ia16/README.md](../x86-ia16/README.md)); the boot path is the same.

| Part | Where | What it does |
| --- | --- | --- |
| Build | `make -f Makefile.tz OBJ=obj/tz IMG=disk/floppy_tz.img` | The tzcc kernel and the commands. A plain `make` builds the older ia16-gcc kernel into `disk/floppy.img`. |
| Disk layout | `Makefile` | LBA 0 = stage1, LBA 1-8 = stage2, LBA 9 on = the kernel, then the FAT12 volume (160 reserved sectors). |
| Boot | `stage1.s`, `stage2.s` | As in `x86-ia16`: stage1 loads stage2 to 0x8000, stage2 stores the boot drive and memory sizes at 0000:0510-0519 and loads the kernel to 0x1000:0000. |
| Kernel start | `crt0.s`, `tz/kmain.c` | The timer (PIT 100Hz) and INT 80h; then the CPU type, the unreal-mode self test and the memory check. Below a 386 or 4MB it halts with a message. |
| Unreal mode | `xmem.s` | Enables A20, enters protected mode for a moment to load 4GB-limit descriptors into FS and GS, and returns to real mode. `xmem_read` / `xmem_write` copy to and from any physical address. |
| Kernel C | `tz/*.c`, `tz/glue.S` | Compiled by tzcc (`--march=ia16`); ia16-gcc is the preprocessor, assembler and linker. `tz/fs.c` is the file system (FAT12) in one tzcc module. |
| Console | `tz/console.c` | The text screen and the 8042 keyboard, plus COM1 at 115200bps 8N1. Input pushed in by `telnetd` is read too. |
| Serial | `uart.s` | Interrupt-driven 16550 receive for COM1 (IRQ4) and COM2 (IRQ3), a 512-byte ring per port. Sending is polled. |
| Commands | `user/` | Built with ia16-gcc. x86 only: `mmio`, `lspci`, `sysup`, `reboot`, `sercon`, `telnetd`, the modem network (`netmodem16.c`). |
| Real-machine tools | `tools/t105_update.py`, `etc/rc.t105` | Update the machine over the serial line; the T105's own `/etc/rc`. |

Memory (from `tz/kexec.c` and `tz/kmain.c`):

| Physical | Use |
| --- | --- |
| 0x00000-0x00FFF | Interrupt vectors, BIOS data area, boot info |
| 0x01000-0x0FFFF | 15 pool blocks (the place stage1 and stage2 used) |
| 0x10000-0x1FFFF | Kernel segment: text, data, bss, per-slot syscall stacks (512B each, 20 slots by default), kernel stack |
| 0x20000-end of conventional memory | Pool of 4KB blocks |
| Above 1MB | Reached only through unreal mode (`mmio`, `xmem_*`). The self test writes and reads back at 2MB. |

## Implementation notes

- **Unreal mode keeps the BIOS.**  After the short trip to protected mode the CPU is in real mode again: BIOS calls,
  16-bit code and segment:offset all work, but a 32-bit offset through FS or GS reaches any byte of the first 4GB.
  FS and GS are used because neither ia16-gcc nor the BIOS touches them. The boot banner says `unreal mode: ok`.
- **The CPU type without 386 instructions.**  `x86_cpu_type` tells 8086/186, 286 and 386 apart from which FLAGS bits
  12-15 can be changed, so the check itself runs on any CPU.
- **The memory floor is 2560KB of extended memory.**  A 4MB machine does not always report 3072KB (QEMU `-m 4`
  reports 2944KB), and a 3MB machine reports 2048KB at most.
- **The kernel's C is compiled by tzcc.**  ia16-gcc assumes SS = DS, which blocks the next step: putting a process's
  data above 1MB is planned as a tzcc memory model for unreal mode. The commands are still built with ia16-gcc.
- **Serial by interrupt.**  Polling either overran the 16-byte FIFO (about 1.4ms at 115200bps) or used all the CPU.
  With the ring, a reader sleeps until a byte arrives, and a paste does not lose bytes.
- **Networking through an RS-232C modem.**  `ntpdate`, `curl` and `telnet` dial out with `ATDT host:port`; the
  link is then raw bytes. `+++` with guard times and `ATH` hang up. The time comes from RFC 868 (port 37).
  A modem gives no DNS, ping or listening socket.
- **One serial port, two users.**  `sercon off` takes COM1 from the console so a modem can use it; while the console
  has COM1, the kernel refuses it to the modem. `telnetd` answers `RING` with `ATA` and shares the console with the
  caller for the length of the call.
- **Looking after it from a distance.**  Files arrive by XMODEM (`rx`). `sysup` rewrites the boot area (boot sector,
  stage2, kernel) only if the new image's BPB matches the disk, and reads each sector back. The kernel refuses writes
  past the boot area. `reboot` restarts through INT 19h without the BIOS POST; `reboot -h` resets the board.

## Running it

- Toolchain: ia16-elf-gcc 6.3.0 with binutils, tzcc (built from `tzcc/`), mtools, dosfstools, `qemu-system-i386`.
- `tz/check.sh` builds the tzcc kernel and boots it in QEMU (`-m 128`), expecting the shell prompt.
- `make run` runs QEMU with 128MB and the console on the terminal; Ctrl-] quits, Ctrl-C goes to the guest.
- The regression suite: `TIZIX_IMG=disk/floppy_tz.img python3 tools/test_interactive.py` on QEMU, or with
  `TIZIX_SERIAL=/dev/ttyS0` on a machine that is already running, at 115200bps 8N1.
- The network layer is chosen at build time: `NET=modem` (the default, `user/netmodem16.c`) or `NET=esp` (ESP-AT,
  `user/netcli16.c`, a temporary stand-in that also allows `dig`, `ping` and `ifconfig`).
- `tools/test_net.py` tests the network on QEMU: COM2 goes to `python/at_modem.py` and a small local HTTP server.
  Set `NET` to the value the image was built with. It takes `disk/floppy.img` unless `TIZIX_IMG` is set.
- Real media: `dd` `disk/floppy_tz.img` to a USB floppy drive, boot a BIOS PC with a 386 or later and 4MB+.
- For networking on real hardware: a serial cable and a Hayes-style modem. A Raspberry Pi with a USB serial adapter
  running `python/at_modem.py --serial /dev/ttyUSB0 --listen 2323` stands in for a WiFi modem. lrzsz (`sx`) sends
  files by XMODEM.
- `tools/t105_update.py` updates the real machine over serial: send the changed files (`--changed`), rewrite the
  kernel (`--kernel`), reboot (`--reboot`) and wait for the prompt. `--qemu IMG` tries the same on QEMU.
- On the T105, `/etc/rc` is `etc/rc.t105`: `sercon off`, `ntpdate`, then `telnetd &`. From then on COM1 belongs to
  the modem, so the machine is no longer reachable on the serial console.

## Open issues

Known:
- Ordinary programs cannot keep their own data above 1MB yet. Only `mmio` and the kernel's `xmem_*` reach it.
- `mmio -w` has no protection; a wrong write can hang the machine.
- The per-slot syscall stacks (20 x 512B) still sit in the kernel's 64KB segment, as in the ia16-gcc kernel.
- `arch/x86-i386-unreal/REALHW.md` is a copy of the `x86-ia16` notes and describes that port, not this one.

Not done: a tzcc memory model that puts process data above 1MB; a NIC driver (`lspci` and `mmio` are there to find
and probe one).
