#!/usr/bin/env python3
"""mkflashdisk.py FATIMG NLOG OUT : lay a FAT12 image out as diskio.c reads it from the flash.
  NLOG physical sectors of 64KB with 127 disk sectors each and a header in the last 512 bytes
  ('T' 'F', the part's number, generation 0, state 0xFC = valid), then the log ('T' 'L', its table empty) and an
  erased spare (all 0xFF). The free clusters of the image are made 0xFF (what an erased flash reads): a part is
  copied into the spare when it is rebuilt, and 0xFF bytes are not programmed."""
import sys
img, nlog, out = sys.argv[1], int(sys.argv[2]), sys.argv[3]
SPP = 127
d = bytearray(open(img, "rb").read())
if len(d) != nlog * SPP * 512:
    sys.exit("mkflashdisk: %s is %d bytes, not %d sectors of 512" % (img, len(d), nlog * SPP))

# the free clusters of the FAT12 volume
le16 = lambda o: d[o] | (d[o + 1] << 8)
if le16(11) != 512:
    sys.exit("mkflashdisk: not 512-byte sectors")
spc, rsv, nfat, nroot, tot, fsz = d[13], le16(14), d[16], le16(17), le16(19), le16(22)
data0 = rsv + nfat * fsz + (nroot * 32 + 511) // 512
nclus = (tot - data0) // spc
fat = d[rsv * 512:(rsv + fsz) * 512]
for c in range(2, nclus + 2):
    o = c * 3 // 2
    v = fat[o] | (fat[o + 1] << 8)
    v = (v >> 4) if c & 1 else (v & 0xFFF)
    if v == 0:
        s = data0 + (c - 2) * spc
        d[s * 512:(s + spc) * 512] = b"\xff" * (spc * 512)

o = bytearray()
for l in range(nlog):
    o += d[l * SPP * 512:(l + 1) * SPP * 512]
    h = bytearray(b"\xff" * 512)
    h[0:6] = bytes([ord("T"), ord("F"), l, 0, 0, 0xFC])
    o += h
lg = bytearray(b"\xff" * 0x10000)
lg[0xFE00:0xFE02] = b"TL"
o += lg
o += b"\xff" * 0x10000
open(out, "wb").write(o)
