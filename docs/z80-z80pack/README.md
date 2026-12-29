# z80pack cpmsim (arch/z80-z80pack)

tizix on z80pack's cpmsim: a simulated Z80 with 64KB RAM, an 8" floppy image, a 4MB hard disk image, a console port and a 100Hz timer.
It is the default target (`make` with no ARCH), and the main regression suite (`sh python/run_regress.sh`) runs here.
It is a simulator only; the real-hardware counterpart is `z80-tkboard`, which shares most of this port's code.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Disks | `make` → `disks/drivea.dsk`, `disks/drivei.dsk` | Drive A: the boot sector, then the kernel (77 tracks x 26 sectors x 128B = 2002 sectors). Drive I: the FAT12 volume, cpmsim's hard disk (255 tracks x 128 sectors x 128B, 4MB). |
| Boot | `boot.s` | Sector 1 of drive A.  It reads `NSEC` = 254 sectors of 128B from sector 2 on to 0x0100 through the FDC ports (10-16, with DMA) and jumps there.  On an error it prints `E` and halts. |
| Kernel start | `crt0.s` | A jump at 0x0100, the stack at 0x9000, and the low vectors (0x0038-0x006C) written at run time.  The rest is shared with the other Z80 ports (`arch/common-z80`). |
| Console | `console.c` | Port 0 = status (not 0 = a byte waits), port 1 = data.  The real board uses the same port numbers. |
| Disk | `diskio.c` | A FatFs sector (512B) is four 128B sectors on drive I.  `disk_raw_rw()` takes 0 or 1, so `/dev/fda` reaches drive A and `/dev/fdb` the FAT volume on drive I. |
| FAT volume | `mkfatdisk.sh` → `../common-z80/mkfatdisk.sh` | 8160 sectors of 512B, two sectors a cluster (`-s 2`). |
| Timer | cpmsim | A 100Hz timer interrupt, the only interrupt source; the ISR goes straight to the shared scheduler. |
| Network | cpmsim ports 50 / 51 | cpmsim's client socket #1.  Its other end is a Hayes modem on the PC, `python/cpmsim.py`, which dials for the guest.  The `net &` daemon (`user/net.c`) talks to it, and to `telnet`, `dig` and others through ring buffers. |
| Simulator | `cpmsim`, `receive` | The original z80pack 1.37, not modified (`make sims` builds them); not in this repository. `cpmsim` needs `receive` next to it or on PATH. |

Memory map (from `src/kmem.h` and `crt0.s`):

| Address | Use |
| --- | --- |
| 0x0038 | Timer ISR (`jp isr`) |
| 0x003B-0x0049 | Fixed entry points: `kexit`, `kputchar`, `kgetchar`, `getticks`, `kprintf` |
| 0x004A-0x004F | `time_get`, `time_set` (Unix seconds) |
| 0x0050-0x006C | `jp (hl)` helper, then shared division / multiply / `memcmp` / `strcmp` |
| 0x0100-0x7FFF | Kernel (code from 0x0120) |
| 0x8000-0x8FFF | Block 0: kernel RAM (statics, scheduler table at 0x8400, VFS nodes, pipe, shell state), kernel stack 0x8E00-0x8FFF |
| 0x9000-0x9FFF | Block 1: the resident DRIVER |
| 0xA000-0xFFFF | Blocks 2-7: processes (4KB each) |

## Implementation notes

- **Vectors are written at run time.**  The kernel runs from RAM, so `crt0.s` stores the `jp` instructions at
  0x0038-0x006C when it starts.  `z80-tkboard` runs from ROM and has the same table burnt in with `.org`.
  The addresses are the same on both, because commands, DRIVER and tzcc link against them (`-g _kputchar=0x003E`).
- **One shared copy of the arithmetic helpers.**  Division, multiplication, `memcmp` and `strcmp` sit behind fixed
  vectors (0x0052-0x006A), so commands use the kernel's copy instead of linking their own.
- **A size guard on the kernel.**  The boot sector loads only 0x0100 + NSEC x 128 bytes.  If the code areas end past
  that, `dd` would cut the image silently and the boot would crash.  The Makefile stops the build instead.
  254 sectors is the hard limit (it reaches 0x8000, the start of kernel RAM).
- **Drive I, not drive B.**  Up to December 2026 the FAT volume was the 250KB floppy in drive B, which had no room for all of
  the CORE and NET [packages](../packages.md).  An old `driveb.dsk` is not used any more; copy files out of it with mtools.
- **One switch of processes is held back.**  While the kernel is inside FatFs (`fs_busy`), the scheduler stays with the same
  process.  FatFs is not reentrant, and two processes in it at once damaged the disk.
- **The network link is a modem.**  cpmsim's client socket goes to one address, read from a file at the start, and cpmsim
  stops the CPU when that connection fails or ends.  So `make run` starts cpmsim through `python/cpmsim.py`: it sets up a
  modem (`at_modem.py`) that never hangs up on cpmsim, writes the file in a temporary directory, and then becomes cpmsim.
  The guest dials with `ATDT host:port` and hangs up with a pause, `+++`, a pause and `ATH`.
- **The peer's hangup comes in the data.**  A modem says `NO CARRIER` there.  `net` holds back bytes that could be its
  beginning for 50ms at most, so commands never see it.  Data with exactly that line in it would end the call.
- **Up to December 2026 cpmsim was a modified one** that understood `ATD` itself.  It is not needed any more.  The clients
  did not change, and on `z80-tkboard` the same `net` name is a different daemon that talks ESP-AT.

## Running it

- Build: `make` (ARCH=z80-z80pack is the default).  SDCC 4.5.0 is needed; Ubuntu's 4.2.0 breaks on `.ifdef`.
- Simulator: `git clone --branch 1.37 https://github.com/udo-munk/z80pack ../z80pack`, then `make sims Z80PACK_DIR=../z80pack`.
  Version 1.38 does not work: its helper programs have other names.
- Run: `make run` boots in cpmsim on this terminal.  Ctrl+\ quits.  `TIZIX_MODEM_LOG=FILE make run` logs the modem.
  `./cpmsim -d disks` works too, without the network.
- Docker: in the `tizix` image, the `tizix` command boots this port; `tizix reset` puts the disk images back.
- Tests: `sh python/run_regress.sh` runs the pty tests on cpmsim (commands, cd/pwd, VFS steps, pipes, `sed`, `dd`,
  spawn, overlays, extra blocks, `vi`, history, `ls`, kill in pipes, wait/wake, arguments, XMODEM `rx`, the modem link).
  It then checks the raw `/dev` reads on the host, the DRIVER size (at most 4096 bytes), the `z80-tkboard` ROM size,
  the tzcc run tests, and the other targets.
- `sh python/run_regress.sh --clean` makes a fresh FAT disk, then runs `make` too.  `make cleandisk` alone rebuilds
  only drive I; the kernel is on drive A, so without `make` an old kernel would be tested.
- `exit` in the shell does not leave the simulator: init starts the shell again.

## Open issues

Known:
- The kernel is at its size limit (NSEC = 254 is the most the layout allows); new kernel code needs room made first.
- The DRIVER must stay within block 1 (4096 bytes).  It still links when it is larger, and then the shell hangs
  without a message; the regression suite checks the size for this reason.

Not done: no real hardware for this target (it is the simulator; see `z80-tkboard`).
