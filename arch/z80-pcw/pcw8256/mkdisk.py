#!/usr/bin/env python3
"""mkdisk.py BOOT.IHX HI.IHX KERNEL.BIN FAT.IMG DISK : build the Amstrad PCW8256 disk (a "MV - CPC" DSK: 40 tracks,
one side, 9 x 512B sectors, ids 0x41-0x49, as arch/z80-amstradcpc; physical sector p = track p / 9, id 0x41 + p % 9).
  p = 0: the boot sector (stage 1 reads it to 0x9000, where boot.s is assembled for),
  p >= 1: the FAT12 volume FAT.IMG (FatFs sector s = p - 1) with the kernel image laid in its reserved sectors from FatFs
  sector 1 (boot.s KFIRST = 2, KSECT = 64), hi.s 0xF000-0xFFFF right after it (HSECT = 8), then the font part of hi.s
  (0xA000-0xA3FF in the screen map, DSECT = 2).  The BPB that mkfs.fat wrote stays as it is."""
import struct, sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "tools"))
from ihx2inc import read_ihx
import dsk

KSECT, HSECT, DSECT, BOOT, FONT = 64, 8, 2, 0x9000, 0xA000
boot_ihx, hi_ihx, kernel_bin, fat_img, out = sys.argv[1:6]
bm = read_ihx(boot_ihx)
hm = read_ihx(hi_ihx)
kernel = open(kernel_bin, "rb").read()
fat = bytearray(open(fat_img, "rb").read())
if struct.unpack_from("<H", fat, 0x0B)[0] != 512: sys.exit("not 512 bytes per sector")
reserved = struct.unpack_from("<H", fat, 0x0E)[0]
if reserved < 1 + KSECT + HSECT + DSECT: sys.exit("reserved sectors %d too few" % reserved)
if len(kernel) > KSECT * 512 - 256: sys.exit("kernel is over %d bytes" % (KSECT * 512 - 256))
hi = bytearray(HSECT * 512)
font = bytearray(DSECT * 512)
for a, v in hm.items():
    if 0xF000 <= a < 0xF000 + len(hi): hi[a - 0xF000] = v
    elif FONT <= a < FONT + len(font): font[a - FONT] = v
    else: sys.exit("hi.s byte at %04x outside 0xF000-0xFFFF and 0x%X-0x%X" % (a, FONT, FONT + len(font) - 1))
fat[512:512 + len(kernel)] = kernel
fat[512 + KSECT * 512:512 + (KSECT + HSECT) * 512] = hi
fat[512 + (KSECT + HSECT) * 512:512 + (KSECT + HSECT + DSECT) * 512] = font

boot = bytearray(512)
for a, v in bm.items():
    if not BOOT <= a < BOOT + 512: sys.exit("boot byte at %04x outside the sector" % a)
    boot[a - BOOT] = v

img = bytes(boot) + bytes(fat)
img += bytes(dsk.TRACKS * dsk.SPT * dsk.SSZ - len(img))
dsk.write_dsk(out, img)
print("mkdisk: kernel %d bytes, hi %d bytes, boot %d bytes, volume %d sectors -> %s"
      % (len(kernel), max(a for a in hm if a >= 0xF000) - 0xF000 + 1, max(bm) - BOOT + 1, len(fat) // 512, out))
