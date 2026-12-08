#!/usr/bin/env python3
"""negidx.py FILE.c ... - refuse p[-1] in a source compiled for the 6502.

SDCC 4.5.0 for the mos6502 compiles an index that is a negative constant as if it were positive: p[-1] reads
p[1] (ldy #1 / lda [DPTR],y). *(p - 1) is compiled right. The asm cannot tell the two apart afterwards, so the
source is checked before it is compiled."""
import re
import sys

bad = 0
for path in sys.argv[1:]:
    s = open(path, errors="replace").read()
    s = re.sub(r"/\*.*?\*/", lambda m: re.sub(r"[^\n]", " ", m.group(0)), s, flags=re.S)   # comments, lines kept
    s = re.sub(r"//[^\n]*", "", s)
    for n, l in enumerate(s.split("\n"), 1):
        if re.search(r"\[\s*-\s*\d", l):
            print("%s:%d: a negative constant index (SDCC mos6502 reads the positive one): write *(p - N): %s"
                  % (path, n, l.strip()))
            bad = 1
sys.exit(bad)
