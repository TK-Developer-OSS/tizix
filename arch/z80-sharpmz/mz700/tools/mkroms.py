#!/usr/bin/env python3
"""mkroms.py OUTDIR : build stand-in ROM files for MAME's mz700, all made by us (no Sharp code or data).
  1z-013a.rom   4KB  tools/monitor.s (loads the first MZF file on the tape and starts it), padded with 0xFF
  mz700fon.int  4KB  the character generator: our 8x8 font (arch/z80-amstradcpc/cpc6128/font.inc) put at the display
                     codes that console.c's asc2dc[] gives each ASCII character (bit 0 = the leftmost pixel)
MAME will warn about wrong checksums; that is expected."""
import os, re, subprocess, sys

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.abspath(os.path.join(here, "../../../.."))
out = sys.argv[1]
os.makedirs(out, exist_ok=True)

tmp = os.path.join(root, "build/arch/z80-sharpmz/rom")
os.makedirs(tmp, exist_ok=True)
subprocess.check_call(["sdasz80", "-o", os.path.join(tmp, "monitor.rel"), os.path.join(here, "monitor.s")])
subprocess.check_call(["sdldz80", "-i", os.path.join(tmp, "monitor.ihx"), os.path.join(tmp, "monitor.rel")],
                      stdout=subprocess.DEVNULL)
subprocess.check_call(["makebin", "-s", "4096", os.path.join(tmp, "monitor.ihx"), os.path.join(tmp, "monitor.bin")])
rom = bytearray(open(os.path.join(tmp, "monitor.bin"), "rb").read())
used = len(rom.rstrip(b"\x00"))
rom[used:] = b"\xff" * (len(rom) - used)
open(os.path.join(out, "1z-013a.rom"), "wb").write(rom)

src = open(os.path.join(root, "arch/z80-amstradcpc/cpc6128/font.inc")).read()
glyphs = [bytes(int(v, 16) for v in re.findall(r"0x[0-9A-Fa-f]{2}", line.split(";")[0]))
          for line in src.splitlines() if line.strip().startswith(".db")]
con = open(os.path.join(here, "../console.c")).read()
m = re.search(r"asc2dc\[96\] = \{(.*?)\};", con, re.S)
codes = [int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]{2}", re.sub(r"/\*.*?\*/", "", m.group(1)))]
assert len(codes) == 96
cg = bytearray(4096)
for i in range(95):                      # ASCII 0x20-0x7E; the first one wins a shared code (space)
    c = codes[i]
    if c == 0 and i: continue
    g = glyphs[i]
    cg[c * 8:c * 8 + 8] = bytes(int("{:08b}".format(b)[::-1], 2) for b in g)
open(os.path.join(out, "mz700fon.int"), "wb").write(cg)
print("mkroms: 1z-013a.rom (%d bytes of code), mz700fon.int -> %s" % (used, out))
