#!/usr/bin/env python3
"""split.py DIR - tzcrt.c into one file per function (DIR/rt_<name>.c), so that the library gives a command only
the runtime functions it calls (each object has one function; the static table of prnuml goes with it)."""
import os, re, sys

src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "tzcrt.c")).read().split("\n")
out = sys.argv[1]
os.makedirs(out, exist_ok=True)
head = [l for l in src if l.startswith("#include")]
body = [l for l in src if not l.startswith("#include")]
start = re.compile(r"^[a-z][^;=]*\b(\w+)\([^;]*\)\s*$")
blocks, cur, name = [], [], None
for l in body:
    m = start.match(l)
    if m and not l.startswith("static"):
        if cur and name is not None:
            blocks.append((name, cur))
        elif cur:
            pre = cur           # comment / static data before the first function
        name, cur = m.group(1), [l]
        # lines collected before this function (comments, statics) belong to it
        continue
    cur.append(l)
if name: blocks.append((name, cur))
# comments and statics sit at the end of the previous block: move the trailing non-function lines to the next one
res = []
carry = []
for name, b in blocks:
    # find the end of the function: the last line that is "}"
    last = max(i for i, l in enumerate(b) if l == "}")
    res.append((name, carry + b[:last + 1]))
    carry = b[last + 1:]
for name, b in res:
    open(os.path.join(out, "rt_%s.c" % name), "w").write("\n".join(head + [""] + b) + "\n")
print(" ".join("rt_%s" % n for n, _ in res))
