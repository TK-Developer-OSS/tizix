#!/usr/bin/env python3
"""test_z80_sharpmz.py - end-to-end test of arch/z80-sharpmz/mz700 on MAME (mz700, no window).
  make ARCH=z80-sharpmz builds disks/tizix.wav (the kernel as an MZF, then the read-only volume); MAME loads it with
  our stand-in monitor, python/test_z80_sharpmz.lua plays the tape motor and rewinds, types the lines through MAME's
  natural keyboard and prints the screen from the kernel's ASCII shadow (0xF400, 40x25).
  The volume is read only: the write test expects a failure, not a file.
  ROMs: our own stand-ins (no Sharp code), made into ~/mame/roms/mz700/ by arch/z80-sharpmz/mz700/tools/mkroms.py
  (run here when missing).  MAME warns about wrong checksums; that is expected.  MAME = the binary (default mame).
  MZ_SNAP=DIR: also save a PNG snapshot of the last screen in DIR.  Usage: python3 python/test_z80_sharpmz.py"""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MAME = os.environ.get("MAME", "mame")
DSK = os.path.join(ROOT, "arch/z80-sharpmz/mz700/disks/tizix.wav")
ROMS = os.path.expanduser("~/mame/roms/mz700")
if not os.path.exists(os.path.join(ROMS, "1z-013a.rom")):
    subprocess.check_call([sys.executable, os.path.join(ROOT, "arch/z80-sharpmz/mz700/tools/mkroms.py"), ROMS])
subprocess.check_call(["make", "-s", "ARCH=z80-sharpmz"], cwd=ROOT,
                      stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
tests = [
    ("echo abc | cat",        "abc"),
    ("ls /bin | wc",          None),
    ("echo hi > /root/t.txt", None),                 # read only: must fail cleanly
    ("cat /etc/rc | grep hw", "hwclock"),
    ("cat /etc/rc",           "rsyslog"),
    ("echo a&b {x} \"q\"",     "a&b {x} q"),
    ("ls /bin",               "vi10.ovl"),            # 66 lines: the screen scrolls
    ("uptime",                "up "),
]
tmp = tempfile.mkdtemp()
try:
    with open(tmp + "/lines", "w") as f:
        f.write("".join(l + "\n" for l, _ in tests))
    tfs = open(DSK[:-4] + ".tfs").read().strip()
    env = dict(os.environ, TZ_LINES=tmp + "/lines", MZ_TFS=tfs)
    for k in ("DISPLAY", "WAYLAND_DISPLAY"): env.pop(k, None)   # with a display MAME (SDL) opens an empty full-screen window, even with -video none
    snap = ["-snapshot_directory", os.environ["MZ_SNAP"]] if os.environ.get("MZ_SNAP") else []
    if snap: env["TZ_SNAP"] = "1"
    out = subprocess.run(["nice", "-n", "19", MAME, "mz700", "-cass", DSK, "-video", "none", "-sound", "none", "-nothrottle"] + snap + [
                          "-skip_gameinfo", "-autoboot_script", os.path.join(ROOT, "python/test_z80_sharpmz.lua")],
                         env=env, capture_output=True, text=True, timeout=1800).stdout
finally:
    shutil.rmtree(tmp)
screens, cur, rew = {}, None, []
for l in out.splitlines():
    if l.startswith("@@REWINDS "): rew.append(l[10:])
    if l.startswith("@@SCREEN "): cur = l[9:]; screens[cur] = []
    elif l == "@@END": cur = None
    elif cur is not None: screens[cur].append(l)
if "timeout" in screens or "0" not in screens:
    print("\n".join(screens.get("timeout", [])) or out)
    print("rewinds:", ", ".join(rew))
    sys.exit("*** no prompt (timeout) ***")
print("rewinds / frame at each prompt:", ", ".join(rew))
print("boot screen tail:", repr("\n".join(screens["0"])[-80:]))
fail = 0
for i, (line, want) in enumerate(tests, 1):
    full = screens.get(str(i))
    if full is None:
        print("FAIL  %s  (no screen)" % line); fail += 1; continue
    # the output of this line: what follows the last line that shows it typed (the whole screen when it has scrolled off)
    at = max([j for j, l in enumerate(full) if l.endswith(line)] or [-1])
    res = "\n".join(full[at + 1:-1])
    if os.environ.get("MZ_V"): print("\n".join(full))
    ok = "EXC" not in res and "out of memory" not in res and (want is None or want in res)
    print("%s  %s" % ("PASS" if ok else "FAIL", line))
    if not ok:
        fail += 1
        print("\n".join(full[-8:]))
print("*** ALL PASS ***" if not fail else "*** %d FAIL ***" % fail)
sys.exit(1 if fail else 0)
