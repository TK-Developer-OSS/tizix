#!/usr/bin/env python3
"""mkroms.py OUTDIR : our own stand-in ROM for MAME's samcoupe (no SAM ROM code; never published with the real one).
  rom31.z5  the ROM of the default BIOS entry ("v3.1"), 32KB: samrom.s (its code at 0, the loader assembled for 0xE000
            kept at ROM 0x0100), 0xFF elsewhere.
MAME warns that the checksums are wrong; that is expected."""
import os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from ihx2inc import read_ihx


def system():
    with tempfile.TemporaryDirectory() as t:
        subprocess.check_call(["sdasz80", "-o", t + "/e.rel", os.path.join(HERE, "samrom.s")])
        subprocess.check_call(["sdldz80", "-n", "-i", t + "/e.ihx", t + "/e.rel"], stdout=subprocess.DEVNULL)
        m = read_ihx(t + "/e.ihx")
    rom = bytearray(b"\xFF" * 0x8000)
    for a, v in m.items():
        if a < 0x0100: rom[a] = v
        elif 0xE000 <= a < 0xE400: rom[0x0100 + a - 0xE000] = v
        else: sys.exit("samrom.s byte at %04x outside 0x0000-0x00FF and 0xE000-0xE3FF" % a)
    return bytes(rom)


out = sys.argv[1] if len(sys.argv) > 1 else os.path.expanduser("~/mame/roms/samcoupe")
os.makedirs(out, exist_ok=True)
for name, data in (("rom31.z5", system()),):
    with open(os.path.join(out, name), "wb") as f: f.write(data)
    print("mkroms: %s/%s (%d bytes)" % (out, name, len(data)))
