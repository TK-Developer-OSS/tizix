#!/usr/bin/env python3
"""mkdisk.py BOOT.IHX KERNEL.BIN DISK : the PC-6001mkII boot disk (drive 0), a raw 1D image (35 tracks x 16 x 256B).
  Sector 0 (track 0, sector 1) = boot.s (starts with "SYS"), sectors 1-127 = the kernel image.  The FAT volume is the
  other disk (drive 1, disks/fat.img).
  NOT SUPPORTED: an unrun draft for a floppy boot, not used by the Makefile (the port boots from the cassette)."""
import sys
from ihx2inc import read_ihx

boot_ihx, kernel_bin, out = sys.argv[1:4]
mem = read_ihx(boot_ihx)
end = max(mem) + 1
if end - 0xF000 > 256: sys.exit("boot sector is %d bytes, over 256" % (end - 0xF000))
boot = bytes(mem.get(a, 0) for a in range(0xF000, 0xF100))
kernel = open(kernel_bin, "rb").read()
if len(kernel) > 127 * 256: sys.exit("kernel is over 127 sectors")
size = 35 * 16 * 256
disk = (boot + kernel).ljust(size, b"\xff")
open(out, "wb").write(disk)
print("mkdisk: boot %d bytes, kernel %d bytes -> %s" % (end - 0xF000, len(kernel), out))
