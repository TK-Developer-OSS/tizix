#!/usr/bin/env python3
"""mknes.py KERNEL.IHX KERNEL.MAP FONT.CHR OVL.TXT OUT.NES : the cartridge image.
  PRG ROM 32KB: the addresses 0x8000-0xFFFF of the link.
  CHR ROM 32KB (4 banks of 8KB): the font at the start of bank 0 (2KB); the overlays (the link's addresses
  0xN7000.., N = the overlay) in what is left, each in one bank, rounded up to 8 bytes. ovl_tab in the PRG ROM
  gets, for each: the CHR bank as bits 4-5 of the latch, the address (high, low), the number of groups of 8.
  iNES header: mapper 3 (CNROM: the nearest that emulators have; tools/run.lua turns the cartridge's own latch
  into it), vertical mirroring."""
import re, sys
ihx, mp, font, ovltxt, out = sys.argv[1:6]
SLOT, SLOT_SIZE = 0x7000, 0x1000
prg = bytearray(b"\xff" * 0x8000)
ovl = {}
ext = 0
for l in open(ihx):
    l = l.strip()
    n, a, t = int(l[1:3], 16), int(l[3:7], 16), int(l[7:9], 16)
    d = bytes.fromhex(l[9:9 + 2 * n])
    if t == 4:
        ext = int.from_bytes(d, "big")
    elif t == 0:
        if ext == 0:
            if a < 0x8000:
                sys.exit("mknes: data at 0x%04X" % a)
            prg[a - 0x8000:a - 0x8000 + n] = d
        else:
            if ext > 0xFF or a < SLOT:
                sys.exit("mknes: the ROM is over 32KB (data at 0x%X%04X)" % (ext, a))
            o = ovl.setdefault(ext, bytearray())
            if len(o) < a - SLOT + n:
                o.extend(bytes(a - SLOT + n - len(o)))
            o[a - SLOT:a - SLOT + n] = d
tab = next(int(m.group(1), 16) for m in (re.match(r"\s+([0-9A-F]{8})\s+ovl_tab\b", l) for l in open(mp)) if m)
names = [l.split(":")[0].split()[1] for l in open(ovltxt) if l.strip()]
chr_ = bytearray(b"\xff" * 0x8000)
f = open(font, "rb").read()
chr_[0:len(f)] = f
free = {0: len(f), 1: 0, 2: 0, 3: 0}          # the next free address in each bank
rep = {}
for d in ovl.values():
    d.extend(bytes(-len(d) % 8))
order = sorted(ovl, key=lambda k: -len(ovl[k]))          # the largest first
for k in order:
    if len(ovl[k]) > SLOT_SIZE:
        sys.exit("mknes: overlay %d (%s) is %d bytes, the slot is %d" % (k, names[k - 1], len(ovl[k]), SLOT_SIZE))

def pack(i, room):                                       # which bank each overlay goes to: a search, the banks
    if i == len(order):                                  # are nearly full
        return []
    n, seen = len(ovl[order[i]]), set()
    for b in (0, 1, 2, 3):
        if room[b] >= n and room[b] not in seen:         # two banks with the same room: the same case
            seen.add(room[b])
            room[b] -= n
            r = pack(i + 1, room)
            room[b] += n
            if r is not None:
                return [b] + r
    return None

where = pack(0, [0x2000 - free[b] for b in range(4)])
if where is None:
    sys.exit("mknes: the CHR ROM is full (%d bytes of overlays, %d free)"
             % (sum(len(d) for d in ovl.values()), sum(0x2000 - v for v in free.values())))
for k, b in zip(order, where):
    d = ovl[k]
    a = free[b]
    free[b] += len(d)
    chr_[b * 0x2000 + a:b * 0x2000 + a + len(d)] = d
    e = tab - 0x8000 + 5 * (k - 1)
    prg[e:e + 5] = bytes([b << 4, a >> 8, a & 0xFF, (len(d) // 8) & 0xFF, (len(d) // 8) >> 8])
    rep[k] = "%s %d" % (names[k - 1], len(d))
open(out, "wb").write(b"NES\x1a" + bytes([2, 4, 0x31, 0]) + bytes(8) + prg + chr_)
print("overlays: " + ", ".join(rep[k] for k in sorted(rep)) + "; CHR ROM free: %d bytes" % sum(0x2000 - v for v in free.values()))
