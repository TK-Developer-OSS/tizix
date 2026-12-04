#!/usr/bin/env python3
"""ihx2bin.py IHX BASE OUT : the bytes of an Intel HEX file from BASE up to the last byte written (a command)."""
import sys
ihx, base, out = sys.argv[1], int(sys.argv[2], 0), sys.argv[3]
mem = {}
for line in open(ihx):
    line = line.strip()
    if not line.startswith(":"):
        continue
    n, addr, typ = int(line[1:3], 16), int(line[3:7], 16), int(line[7:9], 16)
    if typ == 0:
        for i in range(n):
            mem[addr + i] = int(line[9 + 2 * i:11 + 2 * i], 16)
lo = [a for a in mem if a < base]
if lo:
    sys.exit("ihx2bin: bytes below 0x%04X (at 0x%04X)" % (base, min(lo)))
top = max(mem) + 1
open(out, "wb").write(bytes(mem.get(a, 0) for a in range(base, top)))
