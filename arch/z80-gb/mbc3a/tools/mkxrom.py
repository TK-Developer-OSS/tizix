#!/usr/bin/env python3
"""mkxrom.py FIRSTBANK OUT_XROM UOBJ CMD... : the ROM banks of the commands one after the other (CMD.xcode, 16KB each);
the bank number goes into byte 0x14 of UOBJ/CMD.bin (the file in the FAT image)."""
import sys, os
first, out, uobj = int(sys.argv[1]), sys.argv[2], sys.argv[3]
cmds = sys.argv[4:]
rom = bytearray()
for i, c in enumerate(cmds):
    x = open(os.path.join(uobj, c + ".xcode"), "rb").read()
    assert len(x) == 0x4000
    rom += x
    p = os.path.join(uobj, c + ".bin")
    b = bytearray(open(p, "rb").read())
    if first + i > 255:
        sys.exit("mkxrom: too many commands")
    b[0x14] = first + i
    open(p, "wb").write(b)
open(out, "wb").write(rom)
