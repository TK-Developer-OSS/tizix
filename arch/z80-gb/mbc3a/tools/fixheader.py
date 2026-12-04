#!/usr/bin/env python3
"""fixheader.py ROM : pad the image to a power of two (at least 32KB), set the ROM size code (0x148), the header
checksum (0x14D) and the global checksum (0x14E-0x14F) of a Game Boy image."""
import sys
p = sys.argv[1]
d = bytearray(open(p, "rb").read())
size, code = 0x8000, 0
while size < len(d):
    size, code = size * 2, code + 1
d += b"\xff" * (size - len(d))
d[0x146] = 0x00                      # SGB flag: none (makebin leaves 0xFF)
d[0x148] = code                      # 32KB << code
x = 0
for b in d[0x134:0x14D]:
    x = (x - b - 1) & 0xFF
d[0x14D] = x
g = (sum(d) - d[0x14E] - d[0x14F]) & 0xFFFF
d[0x14E], d[0x14F] = g >> 8, g & 0xFF
open(p, "wb").write(d)
