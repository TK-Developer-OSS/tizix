#!/usr/bin/env python3
"""checkmap.py MAP : print the kernel's sizes and stop the build if a part does not fit.
   ROM bank 0 (0x0000-0x3FFF, always mapped): _CODE _HOME _KCONST and the start-up areas; everything FatFs calls
   from its banks must be there. ROM bank 1 (0x4000-0x7FFF): _CODE1. Banks 2 / 3: _FFA / _FFB (16KB each).
   C statics: 0xC000 .. 0xCAFF (the stacks of blocks 1..4 are above, src/kexec.c GB_STACK_TOP)."""
import re, sys
areas, syms = {}, {}
for line in open(sys.argv[1]):
    m = re.match(r"^(_\w+)\s+([0-9A-F]{8})\s+([0-9A-F]{8})\s*=\s*(\d+)\.\s*bytes", line)
    if m:
        areas[m.group(1)] = (int(m.group(2), 16), int(m.group(3), 16))
    for m in re.finditer(r"([0-9A-F]{8})\s+(\w+)", line):
        syms.setdefault(m.group(2), int(m.group(1), 16))

def end(names):
    return max([s + l for a, (s, l) in areas.items() if a in names and l] or [0])

bank0 = end(("_HOME", "_CODE", "_KCONST", "_INITIALIZER", "_GSINIT", "_GSFINAL"))
bank1 = end(("_CODE1",))
ffa = areas.get("_FFA", (0, 0))[1]
ffb = areas.get("_FFB", (0, 0))[1]
end_data = end(("_DATA", "_INITIALIZED", "_BSS", "_HEAP"))
print("bank 0 end 0x%04X (%d free), bank 1 end 0x%04X (%d free), FatFs bank 2 %d bytes (%d free), bank 3 %d (%d free), "
      "statics end 0x%04X (limit 0xCB00)"
      % (bank0, 0x4000 - bank0, bank1, 0x8000 - bank1, ffa, 0x4000 - ffa, ffb, 0x4000 - ffb, end_data))
bad = []
if bank0 > 0x4000:
    bad.append("ROM bank 0 is over 16KB")
if bank1 > 0x8000:
    bad.append("ROM bank 1 is over 16KB")
if ffa > 0x4000 or ffb > 0x4000:
    bad.append("a FatFs bank is over 16KB")
if end_data > 0xCB00:
    bad.append("the C statics reach the stacks at 0xCB00")
# in bank 0: the scheduler and whatever FatFs (banks 2 / 3) calls
need = ("_gb_romread", "_gb_flash", "___ffk2", "___ffk3", "___ffx3",
        "_disk_read", "_disk_write", "_disk_ioctl", "_disk_status", "_disk_initialize",
        "___memcpy", "_memset", "_memcmp", "_strchr", "__divulong", "__mullong")
for s in need + ("isr_timer", "_kexit"):
    if s not in syms:
        if s in need:
            bad.append("%s is not in the map" % s)
    elif syms[s] >= 0x4000:
        bad.append("%s is at 0x%04X, outside ROM bank 0" % (s, syms[s]))
if bad:
    sys.exit("checkmap: " + "; ".join(bad))
