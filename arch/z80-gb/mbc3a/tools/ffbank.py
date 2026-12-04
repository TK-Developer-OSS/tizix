#!/usr/bin/env python3
"""ffbank.py FF.ASM OUT_A OUT_B OUT_STUB : FatFs (src/ff.c, read/write) in two ROM banks.

  ff.c with writing is about 22KB, more than a 16KB bank, and the kernel has no room for it. SDCC's assembly
  output of ff.c is split by function into two modules:
    OUT_A (area _FFA, ROM bank FFA_BANK): f_open/read/write/lseek/sync/close/getfree, and the data of ff.c
    OUT_B (area _FFB, ROM bank FFB_BANK): the rest of the API (mount, directories, unlink, mkdir, rename, ...)
  The low level functions both halves use (CORE: the FAT, the window, the directory walk) are in both banks,
  one copy each (they are static: each module has its own). The source of ff.c is not changed.
  OUT_STUB (area _CODE, ROM bank 0) is what the kernel links against: _f_open etc. map the bank and call the
  function there (ffbank.s: ___ffk2 / ___ffk3), and the few calls from bank A into bank B go through
  ___ffx3 (_ffx_NAME -> _ffb_NAME).
  ff.c must be compiled with --constseg KCONST: its constants are in bank 0 then (a bank cannot read the other).
  Stops if a call between the banks is not a plain `call` (a tail jump or a function pointer would lose the bank)."""
import re, sys

src, out_a, out_b, out_stub = sys.argv[1:5]

API_A = {"_f_open", "_f_read", "_f_write", "_f_lseek", "_f_sync", "_f_close", "_f_getfree"}
CORE = {"_ld_16", "_ld_32", "_st_16", "_st_32", "_move_window", "_sync_window", "_sync_fs", "_clst2sect",
        "_get_fat", "_put_fat", "_create_chain", "_dir_sdi", "_dir_next", "_dir_clear", "_validate",
        "_ld_clust", "_st_clust"}

lines = open(src).read().split("\n")
LABEL = re.compile(r"^(_\w+)(::?)\s*(;.*)?$")
AREA = re.compile(r"^\s*\.area\s+(\w+)")

# ---- segments: ("area", name) switches, ("func", name, lines) in _CODE, ("raw", area, line) elsewhere ----
header, body = [], []
area = None
funcs = {}          # name -> lines
order = []          # the functions of _CODE in order
cur = None
data_syms = set()
for ln in lines:
    m = AREA.match(ln)
    if m:
        area = m.group(1)
        cur = None
        continue
    if area is None:
        if re.match(r"^\s*\.globl\b", ln) or re.match(r"^\s*\.module\b", ln):
            continue
        header.append(ln)
        continue
    m = LABEL.match(ln)
    if area == "_CODE":
        if m:
            cur = m.group(1)
            funcs[cur] = [ln]
            order.append(cur)
        elif cur:
            funcs[cur].append(ln)
        elif ln.strip() and not ln.strip().startswith(";"):
            sys.exit("ffbank: code before the first function: %r" % ln)
        continue
    if m:
        data_syms.add(m.group(1))
    body.append((area, ln))

if not API_A <= set(funcs) or not CORE <= set(funcs):
    sys.exit("ffbank: functions missing in %s: %s" % (src, sorted((API_A | CORE) - set(funcs))))

in_a = API_A | CORE
in_b = (set(funcs) - API_A)          # CORE is in both
only_b = in_b - CORE
api = {f for f in funcs if f.startswith("_f_")}

SYM = re.compile(r"(?<![\w$])(_\w+)")

def refs(name):
    """(symbol, instruction) for every reference in the body of a function"""
    out = []
    for ln in funcs[name][1:]:
        code = ln.split(";")[0]
        for m in SYM.finditer(code):
            ins = code.strip().split()[0] if code.strip() else ""
            out.append((m.group(1), ins))
    return out

cross = set()
for f in in_a:
    for s, ins in refs(f):
        if s in funcs and s not in in_a:
            if ins != "call":
                sys.exit("ffbank: %s reaches %s in the other bank by '%s' (only call is handled)" % (f, s, ins))
            cross.add(s)
for f in only_b | CORE:
    for s, ins in refs(f):
        if s in funcs and s not in in_b:
            sys.exit("ffbank: %s (bank B) refers to %s (bank A only)" % (f, s))
for f in funcs:
    for s, ins in refs(f):
        if s in funcs and ins not in ("call", "jp", "jr") :
            sys.exit("ffbank: %s takes the address of %s (a function pointer would lose the bank)" % (f, s))

def rename(text, table):
    return SYM.sub(lambda m: table.get(m.group(1), m.group(1)), text)

data_tab = {s: "_ffd" + s for s in data_syms}

# bank A: its API as _ffa_f_*, the cross calls to the stubs, the data global
tab_a = dict(data_tab)
tab_a.update({f: "_ffa" + f for f in API_A})
tab_a.update({f: "_ffx" + f for f in cross})
# bank B: its API as _ffb_f_*, the targets of the cross calls global
tab_b = dict(data_tab)
tab_b.update({f: "_ffb" + f for f in api - API_A})
tab_b.update({f: "_ffb" + f for f in cross})
glob_b = {"_ffb" + f for f in (api - API_A) | cross}
glob_a = {"_ffa" + f for f in API_A}

def func_text(name, tab, glob):
    out = []
    for i, ln in enumerate(funcs[name]):
        ln = rename(ln, tab)
        if i == 0:
            m = LABEL.match(ln)
            ln = m.group(1) + ("::" if m.group(1) in glob else ":")
        out.append(ln)
    return out

hdr = [h for h in header if h.strip()]
a = ["\t.module ffa"] + hdr
area = None
for ar, ln in body:
    if ar != area:
        a.append("\t.area %s" % ar)
        area = ar
    m = LABEL.match(ln)
    if m and m.group(1) in data_syms:
        ln = data_tab[m.group(1)] + "::"
    else:
        ln = rename(ln, data_tab)
    a.append(ln)
a.append("\t.area _FFA")
for f in order:
    if f in in_a:
        a += func_text(f, tab_a, glob_a)
open(out_a, "w").write("\n".join(a) + "\n")

b = ["\t.module ffb"] + hdr + ["\t.area _FFB"]
for f in order:
    if f in in_b:
        b += func_text(f, tab_b, glob_b)
open(out_b, "w").write("\n".join(b) + "\n")

st = ["; generated by tools/ffbank.py from %s: the entries of FatFs in ROM bank 0" % src,
      "\t.module ffstub", "\t.area _CODE"]
for f in sorted(api):
    if f in API_A:
        st += ["%s::" % f, "\tld\tde, #_ffa%s" % f, "\tjp\t___ffk2"]
    else:
        st += ["%s::" % f, "\tld\tde, #_ffb%s" % f, "\tjp\t___ffk3"]
for f in sorted(cross):
    st += ["_ffx%s::" % f, "\tld\tde, #_ffb%s" % f, "\tjp\t___ffx3"]
open(out_stub, "w").write("\n".join(st) + "\n")

size = lambda fs: sum(1 for _ in fs)
print("ffbank: bank A %d functions, bank B %d (core %d in both), cross calls A->B: %s"
      % (len(in_a), len(in_b), len(CORE), " ".join(sorted(cross)) or "none"))
