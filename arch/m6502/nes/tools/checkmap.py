#!/usr/bin/env python3
"""checkmap.py MAP [ZPLIMIT] : print the kernel's sizes and stop the build if a part does not fit.
   ROM 0x8000-0xFFF9; the kernel's zero page below 0xB4 (a command's is 0xB4-0xDF); the C statics from 0x0200
   end below 0x0780 (the hot kernel work area, src/kmem.h); what a task keeps over a kyield fits its place in
   bank 0 (crt0.s CTX_SIZE).
   ZPLIMIT (default 0xB4): another end for the kernel's zero page (the selftest kernel runs no command)."""
import re, sys
zplimit = int(sys.argv[2], 0) if len(sys.argv) > 2 else 0xB4
areas = {}
for line in open(sys.argv[1]):
    m = re.match(r"^(\w+)\s+([0-9A-F]{8})\s+([0-9A-F]{8})\s*=\s*(\d+)\.\s*bytes\s*\((.*)\)", line)
    if m and int(m.group(3), 16):
        areas[m.group(1)] = (int(m.group(2), 16), int(m.group(3), 16), m.group(5))
rom = [(s, l) for a, (s, l, f) in areas.items() if 0x8000 <= s < 0x10000 and "ABS" not in f]
zp = [(s, l) for a, (s, l, f) in areas.items() if s < 0x100]
ram = [(s, l) for a, (s, l, f) in areas.items() if 0x200 <= s < 0x8000]
rom_end = max(s + l for s, l in rom)
zp_end = max(s + l for s, l in zp)
ram_end = max([s + l for s, l in ram] or [0x200])
for a, (s, l, f) in sorted(areas.items(), key=lambda x: x[1]):
    print("  %-10s %04X %6d  %s" % (a, s, l, f))
sym = {}
for line in open(sys.argv[1]):
    m = re.match(r"\s+([0-9A-F]{8})\s+(cstk_zp_ylen|cstk_x_ylen)\s", line)
    if m:
        sym[m.group(2)] = int(m.group(1), 16)
ctx = 10 + sym.get("cstk_zp_ylen", 0) + areas.get("OSEG", (0, 0, ""))[1] + sym.get("cstk_x_ylen", 0) + 44
print("ROM end 0x%05X (%d free), zero page end 0x%02X (limit 0x%02X), statics end 0x%04X (limit 0x0780), a task keeps %d bytes (limit 160)"
      % (rom_end, 0xFFFA - rom_end, zp_end, zplimit, ram_end, ctx))
bad = []
if rom_end > 0xFFFA: bad.append("the ROM is over 32KB by %d bytes" % (rom_end - 0xFFFA))
if zp_end > zplimit: bad.append("the kernel's zero page ends at 0x%02X, the limit is 0x%02X" % (zp_end, zplimit))
if ctx > 160: bad.append("a task keeps %d bytes over a kyield, its place has 160" % ctx)
if ram_end > 0x780: bad.append("the C statics reach the kernel work area at 0x0780")
for a, (s, l, f) in areas.items():
    if a.startswith("OVL") and l > 0x1000: bad.append("%s is %d bytes, the slot is 4096" % (a, l))
if bad:
    sys.exit("checkmap: " + "; ".join(bad))
