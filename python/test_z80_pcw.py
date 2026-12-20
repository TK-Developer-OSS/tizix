#!/usr/bin/env python3
"""test_z80_pcw.py - end-to-end test of arch/z80-pcw/pcw8256 on MAME (pcw8256, no window).
  make ARCH=z80-pcw builds disks/pcw.dsk; MAME boots it, python/test_z80_pcw.lua types the lines by pressing the key
  lines (the map is made here from keys.inc) and prints the screen as text from hi.s's shadow (0xF400, 90x32).
  ROMs: our own stand-ins (no Amstrad code), made into ~/mame/roms/pcw8256/ by arch/z80-pcw/pcw8256/tools/mkroms.py
  (run here when missing).  MAME warns about wrong checksums; that is expected.  MAME = the binary (default mame).
  PCW_SNAP=DIR: also save a PNG snapshot of the last screen in DIR.  Usage: python3 python/test_z80_pcw.py"""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MAME = os.environ.get("MAME", "mame")
DEV = os.path.join(ROOT, "arch/z80-pcw/pcw8256")
DSK = os.path.join(DEV, "disks/pcw.dsk")
ROMS = os.path.expanduser("~/mame/roms/pcw8256")
if not os.path.exists(os.path.join(ROMS, "40026.ic701")):
    subprocess.check_call([sys.executable, os.path.join(DEV, "tools/mkroms.py"), ROMS])
subprocess.check_call(["make", "-s", "ARCH=z80-pcw", "DEVICE=pcw8256"], cwd=ROOT,
                      stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
tests = [
    ("echo abc | cat",        "abc"),
    ("ls /bin | wc",          None),
    ("echo hi > /root/t.txt", None),
    ("cat /root/t.txt",       "hi"),
    ("cat /etc/rc",           "rsyslog"),
    ("echo a&b {x} \"q\"",     "a&b {x} q"),
    ("ls /bin",               "vi10.ovl"),            # 66 lines: the screen scrolls
    ("uptime",                "up "),
]
# the key map for the .lua: char -> line, mask, modifier (Shift = line 2 0x20, Extra = line 9 0x02); keys.inc has
# 11 lines of 8 for keys, then 11 for keys_s
tab = [int(x, 16) for l in open(os.path.join(DEV, "keys.inc")) if l.strip().startswith(".db")
       for x in l.split(";")[0].replace(".db", "").replace(",", " ").split()]
keymap = {}
for mod, base in ((None, 0), ((2, 0x20), 88)):
    for b in range(88):
        c = tab[base + b]
        if 32 <= c < 127 or c in (8, 9, 13, 27):
            keymap.setdefault(c, (b // 8, 1 << (b % 8), mod))
for c, k in (("|", "/"), ("\\", "#"), ("^", "6"), ("~", "-"), ("`", "[")):
    b = tab.index(ord(k))
    keymap.setdefault(ord(c), (b // 8, 1 << (b % 8), (9, 0x02)))
tmp = tempfile.mkdtemp()
try:
    shutil.copy(DSK, tmp + "/pcw.dsk")                # the disk is written to; keep the built image as it is
    with open(tmp + "/keys", "w") as f:
        for c, (ln, m, mod) in sorted(keymap.items()):
            f.write("%d %d %d %d %d\n" % (c, ln, m, mod[0] if mod else -1, mod[1] if mod else 0))
    with open(tmp + "/lines", "w") as f:
        f.write("".join(l + "\n" for l, _ in tests))
    env = dict(os.environ, TZ_LINES=tmp + "/lines", TZ_KEYS=tmp + "/keys")
    for k in ("DISPLAY", "WAYLAND_DISPLAY"): env.pop(k, None)   # with a display MAME (SDL) opens an empty full-screen window, even with -video none
    snap = ["-snapshot_directory", os.environ["PCW_SNAP"]] if os.environ.get("PCW_SNAP") else []
    if snap: env["TZ_SNAP"] = "1"
    out = subprocess.run(["nice", "-n", "19", MAME, "pcw8256", "-flop1", tmp + "/pcw.dsk", "-video", "none", "-sound", "none", "-nothrottle"] + snap + [
                          "-skip_gameinfo", "-autoboot_script", os.path.join(ROOT, "python/test_z80_pcw.lua")],
                         env=env, capture_output=True, text=True, timeout=600).stdout
finally:
    shutil.rmtree(tmp)
screens, cur = {}, None
for l in out.splitlines():
    if l.startswith("@@SCREEN "): cur = l[9:]; screens[cur] = []
    elif l == "@@END": cur = None
    elif cur is not None: screens[cur].append(l)
if "timeout" in screens or "0" not in screens:
    print("\n".join(screens.get("timeout", [])) or out)
    sys.exit("*** no prompt (timeout) ***")
print("boot screen tail:", repr("\n".join(screens["0"])[-80:]))
fail = 0
for i, (line, want) in enumerate(tests, 1):
    full = screens.get(str(i))
    if full is None:
        print("FAIL  %s  (no screen)" % line); fail += 1; continue
    # the output of this line: what follows the last line that shows it typed (the whole screen when it has scrolled off)
    at = max([j for j, l in enumerate(full) if l.endswith(line)] or [-1])
    res = "\n".join(full[at + 1:-1])
    if os.environ.get("PCW_V"): print("\n".join(full))
    ok = "EXC" not in res and "out of memory" not in res and (want is None or want in res)
    print("%s  %s" % ("PASS" if ok else "FAIL", line))
    if not ok:
        fail += 1
        print("\n".join(full[-8:]))
print("*** ALL PASS ***" if not fail else "*** %d FAIL ***" % fail)
sys.exit(1 if fail else 0)
