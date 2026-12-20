#!/usr/bin/env python3
"""mkroms.py OUTDIR : build stand-in ROM files for MAME's pc6001mk2, all made by us (no NEC code or data).
  basicrom.62   32KB  tools/p6rom.s (loads the kernel from the tape and starts it), padded with 0xFF
  cgrom60.62     8KB  the character generator: our 8x8 font (arch/z80-amstradcpc/cpc6128/font.inc) in 16-byte cells,
                      rows 2-9, bit 7 = the leftmost pixel; ASCII codes
  cgrom60m.62    8KB  the same
  voicerom.62   16KB  empty (0xFF);  kanjirom.62  32KB  empty
MAME will warn about wrong checksums; that is expected."""
import os, re, subprocess, sys

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.abspath(os.path.join(here, "../../../.."))
out = sys.argv[1]
os.makedirs(out, exist_ok=True)
tmp = os.path.join(root, "build/arch/z80-pc6001/rom")
os.makedirs(tmp, exist_ok=True)
subprocess.check_call(["sdasz80", "-o", os.path.join(tmp, "p6rom.rel"), os.path.join(here, "p6rom.s")])
subprocess.check_call(["sdldz80", "-i", os.path.join(tmp, "p6rom.ihx"), os.path.join(tmp, "p6rom.rel")],
                      stdout=subprocess.DEVNULL)
subprocess.check_call(["makebin", "-s", "32768", os.path.join(tmp, "p6rom.ihx"), os.path.join(tmp, "p6rom.bin")])
rom = bytearray(open(os.path.join(tmp, "p6rom.bin"), "rb").read())
used = len(rom.rstrip(b"\x00"))
rom[used:] = b"\xff" * (len(rom) - used)
open(os.path.join(out, "basicrom.62"), "wb").write(rom)

src = open(os.path.join(root, "arch/z80-amstradcpc/cpc6128/font.inc")).read()
glyphs = [bytes(int(v, 16) for v in re.findall(r"0x[0-9A-Fa-f]{2}", line.split(";")[0]))
          for line in src.splitlines() if line.strip().startswith(".db")]
cg = bytearray(0x2000)
for i, g in enumerate(glyphs):
    c = 0x20 + i
    cg[c * 16 + 2:c * 16 + 10] = g
for name, data in (("cgrom60.62", cg), ("cgrom60m.62", cg), ("voicerom.62", b"\xff" * 0x4000),
                   ("kanjirom.62", b"\xff" * 0x8000)):
    open(os.path.join(out, name), "wb").write(data)
print("mkroms: basicrom.62 (%d bytes of code), cgrom60.62, cgrom60m.62, voicerom.62, kanjirom.62 -> %s" % (used, out))
