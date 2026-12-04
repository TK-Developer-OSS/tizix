#!/usr/bin/env python3
"""run.py ROM [--headless] [--type TEXT ...] [--keys "..."] [--frames N] [--transcript] [--shot DIR] [--peek ADDR:LEN]
Run tizix on MAME's gameboy driver. MAME wants a boot ROM (dmg_boot.bin): ours is used (tools/bootrom.s, built by
make into build/arch/z80-gb/mbc3a/mame/gameboy/), not Nintendo's; MAME warns about its checksum and runs it.
  without --headless: a MAME window, played by hand (make run)
  --headless: no window, as fast as it goes; the presses are made by tools/run.lua, then the screen is printed as text
  --type TEXT: typed on the soft keyboard, then START (Enter); "wait:N" waits N frames; "!TEXT" does not wait for the prompt;
               {ESC} and {^C} in TEXT are those keys of the keyboard
  --keys "...": pad presses (up down left right a b start select, wait:N)
  --transcript: everything the console was given (console.c con_trace, through a write tap)
  --shot DIR: a PNG snapshot of the last screen into DIR
  --peek ADDR:LEN: dump memory at the end (debugging)
  --flash-out FILE: the cartridge ROM with what was written to the flash (tools/flash.lua), when MAME stops
The flash of the cartridge is emulated by tools/flash.lua in both modes (writes are kept only with --flash-out)."""
import argparse, os, re, subprocess, sys, tempfile
from collections import deque

HERE = os.path.dirname(os.path.abspath(__file__))
BUILD = os.path.join(HERE, "../../../../build/arch/z80-gb/mbc3a")
MAME = os.environ.get("MAME", "mame")

ap = argparse.ArgumentParser()
ap.add_argument("rom")
ap.add_argument("--headless", action="store_true")
ap.add_argument("--shot")
ap.add_argument("--keys", default="")
ap.add_argument("--frames", type=int, default=0)
ap.add_argument("--type", action="append", default=[])
ap.add_argument("--transcript", action="store_true")
ap.add_argument("--peek", action="append", default=[])
ap.add_argument("--flash-out", default="")
a = ap.parse_args()

mame = [MAME, "gameboy", "-rompath", os.path.join(BUILD, "mame"), "-cart", os.path.abspath(a.rom), "-skip_gameinfo"]
if not a.headless:
    # the window at 4 x 4 of the 160 x 144 screen, sharp pixels (no filtering)
    # keys: tools/ctrlr/tizixgb.cfg (A = A, B = S or Backspace, START = Enter, SELECT = Right Shift, arrows)
    env = dict(os.environ, TZ_FLASH_OUT=os.path.abspath(a.flash_out) if a.flash_out else "")
    sys.exit(subprocess.call(mame + ["-window", "-nomaximize", "-resolution", "640x576", "-prescale", "4", "-nofilter",
                                     "-ctrlrpath", os.path.join(HERE, "ctrlr"), "-ctrlr", "tizixgb",
                                     "-autoboot_script", os.path.join(HERE, "flash.lua")], env=env))

# ---- the presses, worked out here (the same moves as console.c kbd_move) and played by run.lua ----
KBD = [["abcdefghij", "klmnopqrst", "uvwxyz./-_", "1234567890"],
       ["ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ,:;'", "1234567890"],
       ["!\"#$%&()*+", "<=>?@[\\]^`", "{|}~      ", "1234567890"]]
FN_UNDER = [0, 0, 1, 1, 1, 2, 2, 3, 3, 3]
FN_FIRST = [0, 2, 5, 7]
kb = {"x": 0, "y": 0, "lx": 0, "page": 0}
acts = []

def kmove(x, y, d, lx=0):
    """one move as console.c kbd_move does it: (x, y, lx), lx = the column before going to the function keys"""
    w = 10 if y < 4 else 4
    if d == "right":
        return ((x + 1) % w, y, lx)
    if d == "left":
        return ((x - 1) % w, y, lx)
    back = lambda: lx if FN_UNDER[lx] == x else FN_FIRST[x]
    if d == "down":
        if y == 3: return (FN_UNDER[x], 4, x)
        if y == 4: return (back(), 0, lx)
        return (x, y + 1, lx)
    if y == 0: return (FN_UNDER[x], 4, x)
    if y == 4: return (back(), 3, lx)
    return (x, y - 1, lx)

def press(k):
    acts.append("press " + k)

def goto(tx, ty):
    start = (kb["x"], kb["y"], kb["lx"])
    prev = {start: None}
    q = deque([start])
    end = None
    while q:
        c = q.popleft()
        if c[:2] == (tx, ty):
            end = c
            break
        for d in ("right", "left", "up", "down"):
            n = kmove(c[0], c[1], d, c[2])
            if n not in prev:
                prev[n] = (c, d)
                q.append(n)
    path, c = [], end
    while prev[c]:
        c, d = prev[c]
        path.append(d)
    for d in reversed(path):
        press(d)
    kb["x"], kb["y"], kb["lx"] = end

def type_char(ch):
    if ch == " ":
        goto(0, 4); press("a"); return
    for pg in (kb["page"], 0, 1, 2):
        for y in range(4):
            x = KBD[pg][y].find(ch)
            if x >= 0:
                while kb["page"] != pg:
                    goto(3, 4); press("a"); kb["page"] = (kb["page"] + 1) % 3
                goto(x, y); press("a"); return
    sys.exit("run.py: cannot type %r" % ch)

acts.append("wait 120")
for t in a.type:
    if t.startswith("wait:"):
        acts.append("wait " + t[5:])
        continue
    noprompt = t.startswith("!")             # "!vi x": a program that does not come back to the prompt (wait 300 frames)
    if noprompt:
        t = t[1:]
    for part in re.split(r"(\{ESC\}|\{\^C\})", t):
        if part == "{ESC}":
            goto(2, 4); press("a")
        elif part == "{^C}":
            goto(1, 4); press("a")
        else:
            for ch in part:
                type_char(ch)
    press("start")
    acts.append("wait 300" if noprompt else "prompt")   # until the next prompt is on the screen
for k in a.keys.split():
    if k.startswith("wait:"):
        acts.append("wait " + k[5:])
    else:
        press(k)
acts.append("wait %d" % (a.frames or 30))

mp = os.path.join(BUILD, "obj/kernel.map")
trace = next(int(m.group(1), 16) for m in (re.match(r"\s+([0-9A-F]{8})\s+_con_trace\b", l) for l in open(mp)) if m)

with tempfile.TemporaryDirectory() as tmp:
    with open(tmp + "/acts", "w") as f:
        f.write("\n".join(acts) + "\n")
    env = dict(os.environ, TZ_ACTS=tmp + "/acts", TZ_TRACE=str(trace) if a.transcript else "",
               TZ_PEEK=" ".join(a.peek), TZ_SNAP="1" if a.shot else "",
               TZ_TOOLS=HERE, TZ_FLASH_OUT=os.path.abspath(a.flash_out) if a.flash_out else "")
    for k in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(k, None)                     # with a display, MAME (SDL) opens a window even with -video none
    extra = ["-snapshot_directory", a.shot] if a.shot else []
    r = subprocess.run(mame + ["-video", "none", "-sound", "none", "-nothrottle"] + extra +
                       ["-autoboot_script", os.path.join(HERE, "run.lua")],
                       env=env, capture_output=True, text=True, errors="replace",
                       timeout=int(os.environ.get("TZ_MAME_TIMEOUT", "1800")))   # MAME is killed when it is over
out = r.stdout
if "@@END" not in out:
    sys.exit("run.py: MAME stopped early\n" + r.stdout[-2000:] + r.stderr[-2000:])
print(out[out.index("@@BEGIN") + 8:out.index("@@END")], end="")
