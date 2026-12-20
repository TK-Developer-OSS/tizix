#!/usr/bin/env python3
"""mkdisk.py KERNEL.BIN FAT.IMG DISK : the X1turbo boot disk, a raw 2D image (cylinder-major, side 0 then 1, 16 x 256B).
  Disk sector 0 = the IPL record, 1 = unused, 2 on = the FAT12 volume FAT.IMG with the kernel image laid in its reserved
  sectors from FatFs sector 2 (= disk sector 6, the record's start sector).
  IPL record (PROVISIONAL layout): +00 0x01 = bootable, +01 name (13B), +12 size, +14 load address, +16 exec address,
  +1E start sector (256B units)."""
import struct, sys

kernel_bin, fat_img, out = sys.argv[1:4]
kernel = open(kernel_bin, "rb").read()
fat = bytearray(open(fat_img, "rb").read())
reserved = struct.unpack_from("<H", fat, 0x0E)[0]
if reserved < 2 + (len(kernel) + 511) // 512: sys.exit("reserved sectors %d too few for the kernel" % reserved)
fat[1024:1024 + len(kernel)] = kernel

ipl = bytearray(256)
ipl[0] = 0x01
ipl[1:14] = b"Tizix        "
ipl[0x0E:0x12] = b"Sys "
struct.pack_into("<HHH", ipl, 0x12, len(kernel), 0x0100, 0x0100)
struct.pack_into("<H", ipl, 0x1E, 6)
disk = bytes(ipl) + bytes(256) + bytes(fat)
size = 40 * 2 * 16 * 256
if len(disk) > size: sys.exit("disk is %d bytes, over 2D (%d)" % (len(disk), size))
open(out, "wb").write(disk.ljust(size, b"\xe5"))
print("mkdisk: kernel %d bytes, FAT volume %d bytes -> %s" % (len(kernel), len(fat), out))
