#!/usr/bin/env python3
"""test_z80_x1.py - end-to-end test of arch/z80-x1/x1turbo on MAME (x1turbo, no window).
  make ARCH=z80-x1 builds disks/tizix.2d; MAME boots it, python/test_z80_x1.lua types the lines through MAME's
  natural keyboard and prints the screen as text from text VRAM (I/O 0x3000, 40x25).
  ROMs: our own stand-ins (no Sharp code), made into ~/mame/roms/x1turbo/ by arch/z80-x1/x1turbo/tools/mkroms.py
  (run here when missing).  MAME warns about wrong checksums; that is expected.  MAME = the binary (default mame).
  X1_SNAP=DIR: also save a PNG snapshot of the last screen in DIR.  Usage: python3 python/test_z80_x1.py"""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MAME = os.environ.get("MAME", "mame")
DSK = os.path.join(ROOT, "arch/z80-x1/x1turbo/disks/tizix.2d")
ROMS = os.path.expanduser("~/mame/roms/x1turbo")
if not os.path.exists(os.path.join(ROMS, "ipl.x1t")):
    subprocess.check_call([sys.executable, os.path.join(ROOT, "arch/z80-x1/x1turbo/tools/mkroms.py"), ROMS])
subprocess.check_call(["make", "-s", "ARCH=z80-x1", "DEVICE=x1turbo"], cwd=ROOT,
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
tmp = tempfile.mkdtemp()
try:
    shutil.copy(DSK, tmp + "/x1.2d")                  # the disk is written to; keep the built image as it is
    with open(tmp + "/lines", "w") as f:
        f.write("".join(l + "\n" for l, _ in tests))
    env = dict(os.environ, TZ_LINES=tmp + "/lines")
    for k in ("DISPLAY", "WAYLAND_DISPLAY"): env.pop(k, None)   # with a display MAME (SDL) opens an empty full-screen window, even with -video none
    snap = ["-snapshot_directory", os.environ["X1_SNAP"]] if os.environ.get("X1_SNAP") else []
    if snap: env["TZ_SNAP"] = "1"
    out = subprocess.run(["nice", "-n", "19", MAME, "x1turbo", "-flop1", tmp + "/x1.2d", "-video", "none", "-sound", "none", "-nothrottle"] + snap + [
                          "-skip_gameinfo", "-autoboot_script", os.path.join(ROOT, "python/test_z80_x1.lua")],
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
    if os.environ.get("X1_V"): print("\n".join(full))
    ok = "EXC" not in res and "out of memory" not in res and (want is None or want in res)
    print("%s  %s" % ("PASS" if ok else "FAIL", line))
    if not ok:
        fail += 1
        print("\n".join(full[-8:]))
print("*** ALL PASS ***" if not fail else "*** %d FAIL ***" % fail)
sys.exit(1 if fail else 0)
