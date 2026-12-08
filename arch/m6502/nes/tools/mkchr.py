#!/usr/bin/env python3
"""mkchr.py FONT.H OUT : the font as NES tiles. FONT.H is arch/z80-gb/mbc3a/font.h (ASCII 0x20-0x7F, 16 bytes a
tile, Game Boy order: the two planes of a row side by side). A NES tile is 8 bytes of plane 0, then 8 of plane 1;
only plane 0 is set (colour 1). The tile number is the character code: OUT is 2KB, tiles 0x00-0x7F.
Tiles 1 and 2 are for the soft keyboard (crt0.s TILE_MARK, TILE_LINE)."""
import re, sys
b = [int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2}),", open(sys.argv[1]).read())]
assert len(b) == 96 * 16
out = bytearray(0x800)
for g in range(96):
    t = b[g * 16:g * 16 + 16]
    out[(0x20 + g) * 16:(0x20 + g) * 16 + 8] = bytes(t[0::2])
out[0x01 * 16 + 8:0x01 * 16 + 16] = b"\xff" * 8      # tile 1: full, colour 2 (plane 1)
out[0x02 * 16 + 15] = 0xFE                            # tile 2: its last line (not the last dot: sprite 0
                                                      # is never seen to meet anything at x = 255)
open(sys.argv[2], "wb").write(out)
