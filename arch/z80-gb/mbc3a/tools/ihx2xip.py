#!/usr/bin/env python3
"""ihx2xip.py IHX OUT_BIN OUT_XCODE : a command linked with the code at 0x4000 (a ROM bank) and the data at 0.
  OUT_XCODE = the code, padded to 16KB (the bank).   OUT_BIN = the file in the FAT image: a 0x20 header
  ('T' 'Z' at 0x10, 'X' at 0x13, the ROM bank at 0x14 - mkxrom.py writes it) and the initial data (address 0x1000 of
  the data is the byte at 0x20; BC = the SRAM address of the byte at 0x20 minus 0x1000)."""
import sys
ihx, out_bin, out_x = sys.argv[1:4]
mem = {}
for line in open(ihx):
    line = line.strip()
    if not line.startswith(":"):
        continue
    n, addr, typ = int(line[1:3], 16), int(line[3:7], 16), int(line[7:9], 16)
    if typ == 0:
        for i in range(n):
            mem[addr + i] = int(line[9 + 2 * i:11 + 2 * i], 16)
code = [a for a in mem if a >= 0x4000]
data = [a for a in mem if 0x1000 <= a < 0x4000]   # the data is linked at 0x1000 (sdld takes a base of 0 as "after the code")
stray = [a for a in mem if a < 0x1000]
if stray:
    sys.exit("ihx2xip: bytes below 0x1000 (%s)" % ihx)
if not code or max(code) >= 0x8000:
    sys.exit("ihx2xip: the code does not fit in a bank (%s)" % ihx)
x = bytes(mem.get(a, 0) for a in range(0x4000, max(code) + 1))
x += b"\xff" * (0x4000 - len(x))
d = bytes(mem.get(a, 0) for a in range(0x1000, max(data) + 1)) if data else b""
hdr = bytearray(0x20)
hdr[0x10:0x12] = b"TZ"
hdr[0x13] = ord("X")
if len(d) + 0x20 + 0x140 > 0x2000:
    sys.exit("ihx2xip: the data does not fit in the block (%d bytes, %s)" % (len(d), ihx))
open(out_x, "wb").write(x)
open(out_bin, "wb").write(bytes(hdr) + d)
