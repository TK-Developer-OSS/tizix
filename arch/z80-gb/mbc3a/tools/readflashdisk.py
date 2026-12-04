#!/usr/bin/env python3
"""readflashdisk.py ROM NLOG OUT : the FAT image back out of a cartridge ROM (a dump, or run.py --flash-out), as
  diskio.c reads it: the valid part of each number (the later generation if two), and the latest slot of the log
  over it. Prints the state of each physical sector of 64KB (to stderr). The disk starts at ROM bank 4.
  The reverse of mkflashdisk.py; check the result with fsck.fat -n OUT."""
import sys
rom, nlog, out = open(sys.argv[1], "rb").read(), int(sys.argv[2]), sys.argv[3]
SPP, BASE, HOFF = 127, 4 * 0x4000, 0xFE00

parts, logp = {}, None
for p in range(nlog + 2):
    b = BASE + p * 0x10000
    h = rom[b + HOFF:b + HOFF + 6]
    if h[0:2] == b"TF" and h[5] == 0xFC and h[2] < nlog:
        g = h[3] | (h[4] << 8)
        print("phys %d: part %d gen %d" % (p, h[2], g), file=sys.stderr)
        if h[2] not in parts or ((g - parts[h[2]][1]) & 0xFFFF) < 0x8000:
            parts[h[2]] = (p, g)
    elif h[0:2] == b"TL" and logp is None:
        logp = p
        print("phys %d: log" % p, file=sys.stderr)
    else:
        print("phys %d: %s" % (p, "erased" if rom[b:b + 0x10000] == b"\xff" * 0x10000 else "state %02x" % h[5]),
              file=sys.stderr)
if len(parts) != nlog or logp is None:
    sys.exit("readflashdisk: parts %s, log %s" % (sorted(parts), logp))

d = bytearray()
for l in range(nlog):
    b = BASE + parts[l][0] * 0x10000
    d += rom[b:b + SPP * 512]
lb = BASE + logp * 0x10000
n = 0
for k in range(SPP):
    l, i = rom[lb + HOFF + 0x10 + 2 * k], rom[lb + HOFF + 0x11 + 2 * k]
    if l == 0xFF:
        break
    n += 1
    if l < nlog and i < SPP:
        s = l * SPP + i
        d[s * 512:(s + 1) * 512] = rom[lb + k * 512:lb + (k + 1) * 512]
print("log: %d slots used" % n, file=sys.stderr)
open(out, "wb").write(d)
