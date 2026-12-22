# z80pack cpmsim (arch/z80pack)

tizix on z80pack's cpmsim: a simulated Z80 with 64KB RAM, two 8" floppy images, a console port and a 100Hz timer.
It is the default target (`make` with no ARCH), and the main regression suite (`sh python/run_regress.sh`) runs here.
It is a simulator only; the real-hardware counterpart is `z80board`, which shares most of this port's code.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Disks | `make` → `disks/drivea.dsk`, `disks/driveb.dsk` | Drive A: the boot sector, then the kernel (77 tracks x 26 sectors x 128B = 2002 sectors). Drive B: the FAT12 volume. |
| Boot | `boot.s` | Sector 1 of drive A.  It reads `NSEC` = 254 sectors of 128B from sector 2 on to 0x0100 through the FDC ports (10-16, with DMA) and jumps there.  On an error it prints `E` and halts. |
| Kernel start | `crt0.s` | A jump at 0x0100, the stack at 0x9000, and the low vectors (0x0038-0x006C) written at run time.  The rest is shared with the other Z80 ports (`arch/common-z80`). |
| Console | `console.c` | Port 0 = status (not 0 = a byte waits), port 1 = data.  The real board uses the same port numbers. |
| Disk | `diskio.c` | A FatFs sector (512B) is four 128B floppy sectors on drive B.  `disk_raw_rw()` takes the drive number, so `/dev/fda` and `/dev/fdb` reach drives A and B. |
| FAT volume | `mkfatdisk.sh` → `../common-z80/mkfatdisk.sh` | 500 sectors of 512B, one sector a cluster (`-s 1`), padded to the floppy size (256256B). |
| Timer | cpmsim | A 100Hz timer interrupt, the only interrupt source; the ISR goes straight to the shared scheduler. |
| Network | cpmsim ports 50 / 51 | cpmsim's client socket #1 with ATD dial-on-demand.  The `net &` daemon (`user/net.c`) relays it into a ring buffer for `telnet`, `tzftp` and others. |
| Simulator | `cpmsim`, `receive` | Built from the tizix fork of z80pack 1.37 (`make sims`); not in this repository. `cpmsim` needs `receive` next to it or on PATH. |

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
  0x0038-0x006C when it starts.  `z80board` runs from ROM and has the same table burnt in with `.org`.
  The addresses are the same on both, because commands, DRIVER and tzcc link against them (`-g _kputchar=0x003E`).
- **One shared copy of the arithmetic helpers.**  Division, multiplication, `memcmp` and `strcmp` sit behind fixed
  vectors (0x0052-0x006A), so commands use the kernel's copy instead of linking their own.
- **A size guard on the kernel.**  The boot sector loads only 0x0100 + NSEC x 128 bytes.  If the code areas end past
  that, `dd` would cut the image silently and the boot would crash.  The Makefile stops the build instead.
  254 sectors is the hard limit (it reaches 0x8000, the start of kernel RAM).
- **Small clusters.**  The FAT volume uses 512B clusters.  With the default 2KB clusters the small files of `test_vi`
  no longer fit once there were more than 70 commands.
- **Networking is the simulator's socket.**  cpmsim's ports 50 / 51 dial a TCP host.  The `net` daemon only relays bytes;
  on `z80board` the same `net.bin` name is a different daemon that talks ESP-AT, so the clients are unchanged.

## Running it

- Build: `make` (ARCH=z80pack is the default).  SDCC 4.5.0 is needed; Ubuntu's 4.2.0 breaks on `.ifdef`.
- Run: `make run` boots in cpmsim on this terminal.  Ctrl+\ quits.
- Docker: in the `tizix` image, the `tizix` command boots this port; `tizix reset` puts the disk images back.
- Tests: `sh python/run_regress.sh` runs the pty tests on cpmsim (commands, cd/pwd, VFS steps, pipes, `sed`, `dd`,
  spawn, overlays, extra blocks, `vi`, history, `ls`, kill in pipes, wait/wake, arguments, XMODEM `rx`).
  It then checks the raw `/dev` reads on the host, the DRIVER size (at most 4096 bytes), the `z80board` ROM size,
  the tzcc run tests, and the other targets.
- `sh python/run_regress.sh --clean` makes a fresh FAT disk, then runs `make` too.  `make cleandisk` alone rebuilds
  only drive B; the kernel is on drive A, so without `make` an old kernel would be tested.
- `exit` in the shell does not leave the simulator: init starts the shell again.

## Open issues

Known:
- The kernel is at its size limit (NSEC = 254 is the most the layout allows); new kernel code needs room made first.
- The DRIVER must stay within block 1 (4096 bytes).  It still links when it is larger, and then the shell hangs
  without a message; the regression suite checks the size for this reason.

Not done: no real hardware for this target (it is the simulator; see `z80board`).
