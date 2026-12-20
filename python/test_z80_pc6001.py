#!/usr/bin/env python3
"""test_z80_pc6001.py - end-to-end test of arch/z80-pc6001/mk2 on MAME (pc6001mk2, no window).
  make ARCH=z80-pc6001 builds disks/tizix.p6 (the tape: the kernel, then the read-only volume); MAME plays it into our
  stand-in ROM, python/test_z80_pc6001.lua presses the keys one by one and prints the screen (N60 VRAM, 32x16).
  The volume is read only: the write test expects a failure, not a file.  Slow: 100 bytes a second from the tape, and
  about one pass of it (11 minutes of tape time) a command.
  ROMs: our own stand-ins (no NEC code), made into ~/mame/roms/pc6001mk2/ by arch/z80-pc6001/mk2/tools/mkroms.py
  (run here when missing).  MAME warns about wrong checksums; that is expected.  MAME = the binary (default mame).
  P6_SNAP=DIR: also save a PNG snapshot of the last screen in DIR.  Usage: python3 python/test_z80_pc6001.py"""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MAME = os.environ.get("MAME", "mame")
DSK = os.path.join(ROOT, "arch/z80-pc6001/mk2/disks/tizix.p6")
ROMS = os.path.expanduser("~/mame/roms/pc6001mk2")
if not os.path.exists(os.path.join(ROMS, "basicrom.62")):
    subprocess.check_call([sys.executable, os.path.join(ROOT, "arch/z80-pc6001/mk2/tools/mkroms.py"), ROMS])
subprocess.check_call(["make", "-s", "ARCH=z80-pc6001"], cwd=ROOT,
                      stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
tests = [
    ("echo abc | cat",        "abc"),
    ("ls /bin | wc",          None),
    ("echo hi > /root/t.txt", None),                 # read only: must fail cleanly
    ("cat /etc/rc | grep sys", "rsyslog"),
    ("cat /etc/rc",           "rsyslog"),
    ("echo a&b {x} \"q\"",     "a&b {x} q"),
    ("ls /bin",               "wc.bin"),              # the commands kept on the tape (mkfatdisk.sh)
    ("uptime",                "up "),
]
tmp = tempfile.mkdtemp()
try:
    with open(tmp + "/lines", "w") as f:
        f.write("".join(l + "\n" for l, _ in tests))
    env = dict(os.environ, TZ_LINES=tmp + "/lines")
    for k in ("DISPLAY", "WAYLAND_DISPLAY"): env.pop(k, None)   # with a display MAME (SDL) opens an empty full-screen window, even with -video none
    snap = ["-snapshot_directory", os.environ["P6_SNAP"]] if os.environ.get("P6_SNAP") else []
    if snap: env["TZ_SNAP"] = "1"
    out = subprocess.run(["nice", "-n", "19", MAME, "pc6001mk2", "-cart2", DSK, "-video", "none", "-sound", "none", "-nothrottle"] + snap + [
                          "-skip_gameinfo", "-autoboot_script", os.path.join(ROOT, "python/test_z80_pc6001.lua")],
                         env=env, capture_output=True, text=True, timeout=5400).stdout
finally:
    shutil.rmtree(tmp)
screens, cur, rew = {}, None, []
for l in out.splitlines():
    if l.startswith("@@FRAME "): rew.append(l[8:])
    if l.startswith("@@SCREEN "): cur = l[9:]; screens[cur] = []
    elif l == "@@END": cur = None
    elif cur is not None: screens[cur].append(l)
if "timeout" in screens or "0" not in screens:
    print("\n".join(screens.get("timeout", [])) or out)
    print("frames:", ", ".join(rew))
    sys.exit("*** no prompt (timeout) ***")
print("frame at each prompt:", ", ".join(rew))
print("boot screen tail:", repr("\n".join(screens["0"])[-80:]))
fail = 0
for i, (line, want) in enumerate(tests, 1):
    full = screens.get(str(i))
    if full is None:
        print("FAIL  %s  (no screen)" % line); fail += 1; continue
    # the output of this line: what follows the last line that shows it typed (the whole screen when it has scrolled off)
    at = max([j for j, l in enumerate(full) if l.endswith(line)] or [-1])
    res = "\n".join(full[at + 1:-1])
    if os.environ.get("P6_V"): print("\n".join(full))
    ok = "EXC" not in res and "out of memory" not in res and (want is None or want in res)
    print("%s  %s" % ("PASS" if ok else "FAIL", line))
    if not ok:
        fail += 1
        print("\n".join(full[-8:]))
print("*** ALL PASS ***" if not fail else "*** %d FAIL ***" % fail)
sys.exit(1 if fail else 0)
