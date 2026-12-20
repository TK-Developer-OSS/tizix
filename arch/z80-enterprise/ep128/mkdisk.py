#!/usr/bin/env python3
"""mkdisk.py HI.IHX KERNEL.BIN FAT.IMG DISK : build the Enterprise 128 disk, a raw 720KB image (80 cylinders, 2 sides,
9 x 512B sectors, ids 1-9, in the order cylinder 0 side 0, cylinder 0 side 1, ...; MAME's "ep64" format, .img).
  p = 0: unused (our system ROM does not read a boot sector),
  p >= 1: the FAT12 volume FAT.IMG (FatFs sector s = p - 1) with the kernel image laid in its reserved sectors from FatFs
  sector 1 (tools/exos.s KFIRST = 2, KSECT = 64) and hi.s right after it (HSECT = 8).  The BPB stays as mkfs.fat wrote it."""
import struct, sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "tools"))
from ihx2inc import read_ihx

KSECT, HSECT, TOTAL = 64, 8, 1440
hi_ihx, kernel_bin, fat_img, out = sys.argv[1:5]
hm = read_ihx(hi_ihx)
kernel = open(kernel_bin, "rb").read()
fat = bytearray(open(fat_img, "rb").read())
if struct.unpack_from("<H", fat, 0x0B)[0] != 512: sys.exit("not 512 bytes per sector")
reserved = struct.unpack_from("<H", fat, 0x0E)[0]
if reserved < 1 + KSECT + HSECT: sys.exit("reserved sectors %d too few" % reserved)
if len(kernel) > KSECT * 512 - 256: sys.exit("kernel is over %d bytes" % (KSECT * 512 - 256))
hi = bytearray(HSECT * 512)
for a, v in hm.items():
    if not 0xF000 <= a < 0xF000 + len(hi): sys.exit("hi.s byte at %04x outside 0xF000-0x%X" % (a, 0xF000 + len(hi) - 1))
    hi[a - 0xF000] = v
fat[512:512 + len(kernel)] = kernel
fat[512 + KSECT * 512:512 + (KSECT + HSECT) * 512] = hi

img = bytes(512) + bytes(fat)
img += bytes(TOTAL * 512 - len(img))
if len(img) != TOTAL * 512: sys.exit("image is %d bytes" % len(img))
open(out, "wb").write(img)
print("mkdisk: kernel %d bytes, hi %d bytes, volume %d sectors -> %s" % (len(kernel), max(hm) - 0xF000 + 1, len(fat) // 512, out))
