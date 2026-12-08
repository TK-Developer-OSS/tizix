#!/usr/bin/env python3
"""cstack.py [options] OUTDIR FILE.asm ... - a compiled stack for SDCC's mos6502 code.

SDCC mos6502 gives every function its own static memory for parameters, locals and temporaries (in the zero
page for the temporaries): the kernel asks for 671 bytes of zero page and 1.4KB elsewhere. Functions that are
never active at the same time can share that memory. This tool reads the assembly of all the modules, builds
the call graph, and places each function's memory after the deepest of its callers:

    offset(f) = max over the callers c of (offset(c) + size(c))

so only the deepest call chain costs memory (kernel: 137 bytes of zero page, 463 elsewhere).

  OUTDIR/<file>.asm   the modules with those definitions removed (the symbols become external)
  OUTDIR/cstack.s     the two pools (area ZP: cstk_zp, area BSS: cstk_x) and every symbol's place in them
  OUTDIR/cstack.txt   the report (sizes, the deepest chains, warnings)

Options:
  --static-src FILE.c ...   C sources: locals declared `static` there keep their own memory (they must persist)
  --isr NAME[,NAME]         functions entered from an interrupt: placed after everything else (never shared
                            with the code they interrupt)
What must hold (checked where it can be): no recursion; a function called through a pointer is treated as called
by every function that makes an indirect call.

Two tasks: this code may give its turn to another task only by `jsr kyield`. The memory of the functions that
are active then (those from which a kyield can be reached) is the first cstk_zp_ylen / cstk_x_ylen bytes of the
pools at most: the two symbols are in cstack.s, and kyield keeps those bytes per task.
"""
import collections
import os
import re
import sys

args = sys.argv[1:]
static_src, isr = [], []
while args and args[0].startswith("--"):
    o = args.pop(0)
    if o == "--static-src":
        while args and args[0].endswith(".c"):
            static_src.append(args.pop(0))
    elif o == "--isr":
        isr = args.pop(0).split(",")
    else:
        sys.exit("unknown option " + o)
outdir, files = args[0], args[1:]

static_names = set()
for p in static_src:
    for l in open(p, errors="replace"):
        m = re.match(r"\s+static\s+(?!const\b)[\w\s\*]*?(\w+)\s*(\[[^\]]*\])?\s*(=|;)", l)
        if m:
            static_names.add(m.group(1))

DATA_AREAS = ("ZP", "OSEG", "BSS", "DATA", "_DATA")
syms = {}                                   # name -> (area, size, file)
funcs = {}                                  # name -> set(callees)
ffile = {}
autos = collections.defaultdict(set)
indirect, addr_taken, dup, yielders = set(), set(), set(), set()
lines = {}
for path in files:
    L = open(path, errors="replace").read().split("\n")
    lines[path] = L
    area, cur, pend, info = None, None, None, None
    for l in L:
        m = re.match(r"\s*\.area\s+(\w+)", l)
        if m:
            area, pend = m.group(1), None
            continue
        m = re.match(r";Allocation info for local variables in function '(\w+)'", l)
        if m:
            info = m.group(1)
            continue
        m = re.match(r";.*Allocated with name '(\w+)'", l)
        if m and info:
            autos[info].add(m.group(1))
            continue
        m = re.match(r"(\w+):\s*$", l)
        if m:
            if area in DATA_AREAS:
                pend = m.group(1)
            elif area in ("CODE", "_CODE") and m.group(1).startswith("_"):
                cur = m.group(1)[1:]
                if cur in funcs:
                    dup.add(cur)
                funcs.setdefault(cur, set())
                ffile[cur] = path
            continue
        m = re.match(r"\s*\.ds\s+(\d+)", l)
        if m and pend:
            syms[pend] = (area, int(m.group(1)), path)
            pend = None
            continue
        if l.startswith(";"):
            continue
        m = re.match(r"\s*(jsr|jmp)\s+_(\w+)\s*$", l)
        if m and cur:
            funcs[cur].add(m.group(2))
            continue
        if cur and re.match(r"\s*jsr\s+kyield\b", l):
            yielders.add(cur)
        if cur and re.match(r"\s*(jsr\s+__sdcc_indirect_jsr|jmp\s+\[)", l):
            indirect.add(cur)
        for m in re.finditer(r"[#(]\s*[<>]?\(?_(\w+)\b", l):
            addr_taken.add(m.group(1))
        m = re.match(r"\s*\.dw\s+#?\(?_(\w+)", l)
        if m:
            addr_taken.add(m.group(1))
addr_taken &= set(funcs)
for f in indirect:
    funcs[f] |= addr_taken

# which function owns a symbol
names = sorted(funcs, key=len, reverse=True)
own = collections.defaultdict(lambda: ([], []))      # func -> (zp syms, other syms), in file order
kept = 0
for s, (area, n, path) in syms.items():
    f = None
    for fn in names:
        if s.startswith("_" + fn + "_") and (s in autos[fn] or re.search(r"_(sloc\d+_\d+_\d+|PARM_\d+)$", s)):
            f = fn
            break
    if not f or f in dup:
        continue
    m = re.match(r"_" + re.escape(f) + r"_(\w+?)_\d+_\d+$", s)
    if m and m.group(1) in static_names:
        kept += n
        continue
    own[f][0 if area in ("ZP", "OSEG") else 1].append((s, n))
size = {f: (sum(n for _, n in own[f][0]), sum(n for _, n in own[f][1])) for f in funcs}

# offsets: after the deepest caller. The functions of an interrupt start after everything else.
callers = collections.defaultdict(set)
for f in funcs:
    for c in funcs[f]:
        if c in funcs:
            callers[c].add(f)
sys.setrecursionlimit(20000)
recursive = set()

def reach(roots):
    seen, todo = set(), list(roots)
    while todo:
        f = todo.pop()
        if f in seen or f not in funcs:
            continue
        seen.add(f)
        todo.extend(funcs[f])
    return seen

isr_set = reach(isr)
main_set = set(funcs) - isr_set
shared = isr_set & reach(f for f in main_set if not (callers[f] - isr_set))
shared = set(f for f in isr_set if callers[f] - isr_set)   # called from outside the interrupt's own tree too

def offsets(group, base):
    off, onpath = {}, []
    def go(f):
        if f in off:
            return off[f]
        if f in onpath:
            recursive.add(f)
            return base
        onpath.append(f)
        z, x = base
        for c in callers[f]:
            if c in group:
                cz, cx = go(c)
                z, x = max(z, cz + size[c][0]), max(x, cx + size[c][1])
        onpath.pop()
        off[f] = (z, x)
        return off[f]
    for f in group:
        go(f)
    top = (max([base[0]] + [off[f][0] + size[f][0] for f in group]),
           max([base[1]] + [off[f][1] + size[f][1] for f in group]))
    return off, top

off, top_main = offsets(main_set, (0, 0))
off_i, top = offsets(isr_set, top_main)
off.update(off_i)

# what a kyield must keep: the memory of the functions from which one can be reached
ylive, todo = set(), list(yielders)
while todo:
    f = todo.pop()
    if f not in ylive:
        ylive.add(f)
        todo.extend(callers[f])
ylen = [max([0] + [off[f][k] + size[f][k] for f in ylive]) for k in (0, 1)]

place = {}                                    # symbol -> (pool, offset)
for f in funcs:
    for k in (0, 1):
        o = off[f][k]
        for s, n in own[f][k]:
            place[s] = (k, o)
            o += n

# a parameter of g must not be written before a call to another function whose memory may overlap it
warn = []
for path, L in lines.items():
    cur, pending = None, {}
    for l in L:
        m = re.match(r"_(\w+):\s*$", l)
        if m and m.group(1) in funcs:
            cur, pending = m.group(1), {}
            continue
        if l.startswith(";") or not cur:
            continue
        m = re.search(r"\b(?:sta|stx|sty)\s+\*?\(?(_(\w+)_PARM_\d+)", l)
        if m and m.group(1) in place:
            g = m.group(2)
            if g in funcs and g != cur:
                pending[g] = 1
            continue
        m = re.match(r"\s*jsr\s+_(\w+)\s*$", l)
        if m:
            h = m.group(1)
            for g in list(pending):
                if h == g:
                    del pending[g]
                elif h in funcs and (size[h][0] or size[h][1] or funcs[h]):
                    warn.append("%s: parameter of %s written before the call to %s" % (cur, g, h))
if recursive:
    warn.append("recursion through: " + ", ".join(sorted(recursive)))
if shared:
    warn.append("called from an interrupt and from outside it: " + ", ".join(sorted(shared)))
if dup:
    warn.append("same function name in two modules (left alone): " + ", ".join(sorted(dup)))

# output
os.makedirs(outdir, exist_ok=True)
for path, L in lines.items():
    out, ext, i = [], [], 0
    while i < len(L):
        m = re.match(r"(\w+):\s*$", L[i])
        if m and m.group(1) in place and i + 1 < len(L) and re.match(r"\s*\.ds\s+\d+", L[i + 1]):
            ext.append(m.group(1))
            i += 2
            continue
        out.append(L[i])
        i += 1
    head = ["\t.globl " + s for s in ext]
    k = next((j for j, l in enumerate(out) if re.match(r"\s*\.optsdcc", l)), 0)
    out[k + 1:k + 1] = head
    open(os.path.join(outdir, os.path.basename(path)), "w").write("\n".join(out))

with open(os.path.join(outdir, "cstack.s"), "w") as o:
    o.write("; generated by cstack.py: the pools of the compiled stack and every symbol's place in them\n")
    o.write("\t.module cstack\n\t.area ZP (PAG)\ncstk_zp::\n\t.ds %d\n\t.area BSS\ncstk_x::\n\t.ds %d\n" % top)
    o.write("cstk_zp_ylen == %d\n\t.globl cstk_zp_ylen\ncstk_x_ylen == %d\n\t.globl cstk_x_ylen\n" % tuple(ylen))
    for s in sorted(place, key=lambda s: (place[s], s)):
        k, n = place[s]
        o.write("%s == %s + %d\n\t.globl %s\n" % (s, ("cstk_zp", "cstk_x")[k], n, s))

def chain(k):
    f = max(funcs, key=lambda f: off[f][k] + size[f][k])
    path = [f]
    while True:
        cs = [c for c in callers[f] if off[c][k] + size[c][k] == off[f][k] and c in off]
        if not cs or off[f][k] == 0:
            break
        f = cs[0]
        path.append(f)
    return " > ".join("%s(%d)" % (f, size[f][k]) for f in reversed(path))

with open(os.path.join(outdir, "cstack.txt"), "w") as o:
    tz, tx = sum(s[0] for s in size.values()), sum(s[1] for s in size.values())
    rep = ["functions: %d (through pointers: %d, with indirect calls: %d)" % (len(funcs), len(addr_taken), len(indirect)),
           "zero page: %d bytes -> %d   (interrupt part: %d)" % (tz, top[0], top[0] - top_main[0]),
           "elsewhere: %d bytes -> %d   (interrupt part: %d)" % (tx, top[1], top[1] - top_main[1]),
           "static locals left alone: %d bytes" % kept,
           "kept per task over a kyield: zero page %d, elsewhere %d (from: %s)" % (ylen[0], ylen[1], " ".join(sorted(yielders)) or "-"),
           "deepest zero page chain: " + chain(0),
           "deepest other chain:     " + chain(1)] + ["WARNING: " + w for w in warn]
    o.write("\n".join(rep) + "\n")
    print("\n".join(rep))
