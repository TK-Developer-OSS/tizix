#!/usr/bin/env python3
"""ovl.py SPEC OUTDIR FILE.asm ... - move functions of SDCC's mos6502 assembly into overlays.

The PRG ROM is 32KB and the kernel is more. The functions named in SPEC leave the ROM: they are assembled into
the areas OVL1, OVL2, ... (all linked at the overlay slot in the cartridge RAM), kept in the CHR ROM, and read
into the slot when one of them is called (crt0.s ovl_enter). In the ROM each one leaves an entry of 6 bytes
under its own name, so callers are not changed:

    _f:   jsr ovl_enter
          .db overlay
          .dw ovr_f            the function itself, in the overlay

Calls between functions of the same overlay go straight to ovr_f.

SPEC: one overlay a line, "name: function function ..." (# starts a comment). A name that is a static
function in several modules means all of them. "function@text" is the rest of a function from the source line
that has text (compared without spaces): the start of the function stays in the ROM and runs into an entry for
the rest. Local labels must not be used across that line (checked).
A line with the name "*" lists small functions that every overlay shares: each overlay that uses one gets its
own copy (ovrN_f), so that calling it does not read another overlay. They have no entry in the ROM: code in
the ROM must not call them (checked).
"+function" in an overlay's line is one more copy of a function that lives in another overlay, for this overlay
only: what a loop here calls again and again.
  OUTDIR/<file>.asm   the modules, changed
  OUTDIR/ovltab.s     ovl_tab (5 bytes an overlay, filled in by tools/mknes.py) and the areas
  OUTDIR/ovl.txt      the overlays and their functions (the sizes are checked after the link, tools/checkmap.py)
"""
import collections
import os
import re
import sys

spec, outdir, files = sys.argv[1], sys.argv[2], sys.argv[3:]
ovl_of, names, tails, shared = {}, [], {}, set()
extra = collections.defaultdict(set)     # function: the overlays with a copy of their own
for l in open(spec):
    l = l.split("#")[0].strip()
    if not l:
        continue
    name, fs = l.split(":")
    if name.strip() == "*":
        shared |= set(fs.split())
        continue
    names.append(name.strip())
    for f in fs.split():
        if f.startswith("+"):
            extra[f[1:]].add(len(names))
            continue
        if "@" in f:
            f, text = f.split("@")
            tails[f] = (len(names), text)
            continue
        if f in ovl_of:
            sys.exit("ovl: %s is in two overlays" % f)
        ovl_of[f] = len(names)

FUNC = re.compile(r"^_(\w+):\s*$")
SYM = re.compile(r"(?<![\w$.])_(\w+)(?![\w$])")
mods, glob, found = {}, set(), set()
for path in files:
    L = open(path, errors="replace").read().split("\n")
    g = set(m.group(1) for l in L for m in [re.match(r"\s*\.globl\s+_(\w+)", l)] if m)
    area, defined = None, set()
    for l in L:
        m = re.match(r"\s*\.area\s+(\w+)", l)
        if m:
            area = m.group(1)
        m = FUNC.match(l)
        if m and area == "CODE":
            defined.add(m.group(1))
    mods[path] = (L, g, defined)
    glob |= defined & g
    found |= defined
missing = (set(ovl_of) | set(tails) | shared | set(extra)) - found
if missing:
    sys.exit("ovl: not found: " + " ".join(sorted(missing)))

if shared & set(ovl_of):
    sys.exit("ovl: shared and in an overlay: " + " ".join(sorted(shared & set(ovl_of))))
# the bodies of the shared functions (from the label to the next function or area)
body, home, need = {}, {}, collections.defaultdict(set)
for path, (L, g, defined) in mods.items():
    area = None
    for i, l in enumerate(L):
        m = re.match(r"\s*\.area\s+(\w+)", l)
        if m:
            area = m.group(1)
        m = FUNC.match(l)
        if m and area == "CODE" and (m.group(1) in shared or m.group(1) in extra):
            end = next((j for j in range(i + 1, len(L)) if FUNC.match(L[j]) or re.match(r"\s*\.area\s", L[j])), len(L))
            body[m.group(1)], home[m.group(1)] = L[i + 1:end], path


def redirect(l, cur, defined):
    """the symbols of a line of code in overlay cur: calls inside the overlay do not go through the entry"""
    def direct(m):
        f = m.group(1)
        if f in shared:
            if not cur:
                sys.exit("ovl: the shared function %s is used by code in the ROM" % f)
            need[cur].add(f)
            return "ovr%d_%s" % (cur, f)
        if cur and cur in extra.get(f, ()):
            need[cur].add(f)
            return "ovr%d_%s" % (cur, f)
        if cur and ovl_of.get(f) == cur and (f in defined or (f in glob and f not in defined)):
            return "ovr_" + f
        return m.group(0)
    code, sep, rem = l.partition(";")
    return SYM.sub(direct, code) + sep + rem


os.makedirs(outdir, exist_ok=True)
outs = {}
for path, (L, g, defined) in mods.items():
    out, area, cur = [], None, 0          # cur: the overlay of the function being copied (0 = the ROM)
    fn, done, skip = None, set(), False
    for i, l in enumerate(L):
        if fn in tails and fn not in done and area == "CODE" and l.startswith(";") and \
                re.sub(r"\s", "", tails[fn][1]) in re.sub(r"\s", "", l) and re.match(r";\s*[\w./]+: \d+:", l):
            # the rest of this function goes to the overlay
            end = next((j for j in range(i, len(L)) if FUNC.match(L[j])), len(L))
            start = max(j for j in range(i) if FUNC.match(L[j]))
            labs = lambda X: set(m.group(1) for x in X for m in [re.match(r"(\d+\$):", x)] if m)
            refs = lambda X: set(m for x in X if not x.startswith(";") for m in re.findall(r"\b(\d+\$)(?!:)", x))
            head, tail = L[start:i], L[i:end]
            if (refs(head) & labs(tail)) or (refs(tail) & labs(head)):
                sys.exit("ovl: %s cannot be cut at '%s': local labels are used across the line" % (fn, tails[fn][1]))
            cur = tails[fn][0]
            out += ["\tjsr\tovl_enter", "\t.db\t%d" % cur, "\t.dw\tovr_%s_tail" % fn,
                    "\t.area OVL%d" % cur, "ovr_%s_tail:" % fn]
            done.add(fn)
        m = re.match(r"\s*\.area\s+(\w+)", l)
        if m:
            skip = False
            area = m.group(1)
            if area == "CODE" and cur:
                l = "\t.area OVL%d" % cur
            out.append(l)
            continue
        m = FUNC.match(l)
        if m and area == "CODE":
            f = m.group(1)
            fn = f
            skip = f in shared            # a shared function: only its copies are assembled
            if skip:
                if cur:
                    out.append("\t.area CODE")
                cur = 0
                continue
            k = ovl_of.get(f, 0)
            if k:
                out += ["\t.area CODE", "_%s:" % f, "\tjsr\tovl_enter", "\t.db\t%d" % k, "\t.dw\tovr_%s" % f,
                        "\t.area OVL%d" % k, "ovr_%s:" % f]
                if f in g:
                    out.append("\t.globl ovr_%s" % f)
            else:
                if cur:
                    out.append("\t.area CODE")
                out.append(l)
            cur = k
            continue
        if skip:
            continue
        if area == "CODE" and not l.startswith(";") and not re.match(r"\s*\.globl\s", l):
            l = redirect(l, cur, defined)
        elif re.match(r"\s*\.globl\s+_(\w+)", l) and re.match(r"\s*\.globl\s+_(\w+)", l).group(1) in shared:
            continue
        out.append(l)
    cut = set(tails) & defined - done
    if cut:
        sys.exit("ovl: the line to cut at was not found in: " + " ".join(sorted(cut)))
    outs[path] = out
# the copies of the shared functions, in the module that has the function (a copy may need another one)
made = set()
while True:
    todo = [(k, f) for k in sorted(need) for f in sorted(need[k]) if (k, f) not in made]
    if not todo:
        break
    for k, f in todo:
        made.add((k, f))
        defined = mods[home[f]][2]
        outs[home[f]] += ["\t.area OVL%d" % k, "ovr%d_%s:" % (k, f)] + \
                         [l if l.startswith(";") else redirect(l, k, defined) for l in body[f]]
for path, out in outs.items():
    open(os.path.join(outdir, os.path.basename(path)), "w").write("\n".join(out))

with open(os.path.join(outdir, "ovltab.s"), "w") as o:
    o.write("; generated by tools/ovl.py\n\t.module ovltab\n")
    for k in range(1, len(names) + 1):
        o.write("\t.area OVL%d\n" % k)
    o.write("\t.area CODE\novl_tab::\n\t.ds\t%d\n" % (5 * max(len(names), 1)))
with open(os.path.join(outdir, "ovl.txt"), "w") as o:
    for k, n in enumerate(names, 1):
        o.write("%d %s: %s\n" % (k, n, " ".join(sorted([f for f in ovl_of if ovl_of[f] == k] +
                                                       [f + "@" for f in tails if tails[f][0] == k]) +
                                                ["(" + f + ")" for f in sorted(need[k])])))
