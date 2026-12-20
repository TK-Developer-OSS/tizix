#!/usr/bin/env python3
"""mkroms.py OUTDIR : build stand-in ROM files for MAME's x1turbo, all made by us (no Sharp code or data).
  ipl.x1t           32KB  tools/ipl.s (a minimal IPL that boots the tizix disk), padded with 0xFF
  fnt0808_turbo.x1   2KB  8x8 ASCII font from arch/z80-amstradcpc/cpc6128/font.inc (our own genfont.py font)
  ank.fnt            8KB  the same font doubled to 8x16 (first 4KB) + 8x8 copy
  kanji1..4.rom     32KB  each, empty (0x00)
MAME will warn about wrong checksums; that is expected."""
import os, re, subprocess, sys

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.abspath(os.path.join(here, "../../../.."))
out = sys.argv[1]
os.makedirs(out, exist_ok=True)

# IPL
tmp = os.path.join(here, "build")
os.makedirs(tmp, exist_ok=True)
subprocess.check_call(["sdasz80", "-o", os.path.join(tmp, "ipl.rel"), os.path.join(here, "ipl.s")])
subprocess.check_call(["sdldz80", "-i", os.path.join(tmp, "ipl.ihx"), os.path.join(tmp, "ipl.rel")],
                      stdout=subprocess.DEVNULL)
subprocess.check_call(["makebin", "-s", "32768", os.path.join(tmp, "ipl.ihx"), os.path.join(tmp, "ipl.bin")])
ipl = bytearray(open(os.path.join(tmp, "ipl.bin"), "rb").read())
used = len(ipl.rstrip(b"\xff").rstrip(b"\x00"))
ipl[used:] = b"\xff" * (len(ipl) - used)
open(os.path.join(out, "ipl.x1t"), "wb").write(ipl)

# font
src = open(os.path.join(root, "arch/z80-amstradcpc/cpc6128/font.inc")).read()
glyphs = [bytes(int(v, 16) for v in re.findall(r"0x[0-9A-Fa-f]{2}", line.split(";")[0]))
          for line in src.splitlines() if line.strip().startswith(".db")]
f8 = bytearray(256 * 8)
for i, g in enumerate(glyphs):
    f8[(0x20 + i) * 8:(0x21 + i) * 8] = g
open(os.path.join(out, "fnt0808_turbo.x1"), "wb").write(f8)
f16 = bytearray(0x2000)
for c in range(256):
    for r in range(8):
        f16[c * 16 + r * 2] = f16[c * 16 + r * 2 + 1] = f8[c * 8 + r]
open(os.path.join(out, "ank.fnt"), "wb").write(f16)
for n in range(1, 5):
    open(os.path.join(out, "kanji%d.rom" % n), "wb").write(bytes(0x8000))
print("mkroms: IPL %d bytes -> %s" % (used, out))
