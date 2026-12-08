#!/usr/bin/env python3
"""mkbin.py IHX MAP OUT.bin - a command's file: the bytes from 0x6000 on. Stops if the command's zero page
passes 0xDF or its memory the end of the bank."""
import re, sys
mem = {}
for l in open(sys.argv[1]):
    if l.startswith(":") and l[7:9] == "00":
        n, a = int(l[1:3], 16), int(l[3:7], 16)
        for i in range(n):
            mem[a + i] = int(l[9 + 2 * i:11 + 2 * i], 16)
end = max(mem) + 1
if min(mem) < 0x6000:
    sys.exit("mkbin: bytes below 0x6000")
zp_end = ram_end = 0
for l in open(sys.argv[2]):
    m = re.match(r"^(\w+)\s+([0-9A-F]{8})\s+([0-9A-F]{8})\s*=", l)
    if m and int(m.group(3), 16):
        s, e = int(m.group(2), 16), int(m.group(2), 16) + int(m.group(3), 16)
        if s < 0x100: zp_end = max(zp_end, e)
        elif s >= 0x6000: ram_end = max(ram_end, e)
if zp_end > 0xE0: sys.exit("mkbin: the zero page ends at 0x%02X (limit 0xE0)" % zp_end)
if ram_end > 0x8000: sys.exit("mkbin: the memory ends at 0x%04X" % ram_end)
open(sys.argv[3], "wb").write(bytes(mem.get(a, 0) for a in range(0x6000, end)))
print("%s: file %d bytes, memory to 0x%04X (%d free), zero page to 0x%02X"
      % (sys.argv[3].split("/")[-1], end - 0x6000, ram_end, 0x8000 - ram_end, max(zp_end, 0xB4) - 1))
