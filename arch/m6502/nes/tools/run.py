#!/usr/bin/env python3
"""run.py ROM --sd IMAGE [--headless] [--until TEXT] [--frames N] [--shot DIR] [--peek ADDR:LEN]
Run tizix on MAME's nes driver. tools/run.lua stands in for the cartridge's logic (the latch at 0x5000, the
banks of the RAM, the SD card on IMAGE) in both modes.
  without --headless: a MAME window (make run)
  --headless: no window, as fast as it goes; then the console's output and the screen are printed as text
  --until TEXT: wait until the console's output ends with TEXT (several: one after the other)
  --out N: then N lines of text straight into the console's ring (a test of the screen's scrolling)
  --frames N: then N more frames (default 30)
  --shot DIR: a PNG snapshot of the last screen into DIR
  --peek ADDR:LEN: dump memory at the end (debugging)
  --map FILE: the linker's map of ROM (default: the one of make)
MAME takes the PPU as a PAL one unless told: -cart with an iNES file runs the NTSC console "nes"."""
import argparse, os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
BUILD = os.path.join(HERE, "../../../../build/arch/m6502/nes")
MAME = os.environ.get("MAME", "mame")

ap = argparse.ArgumentParser()
ap.add_argument("rom")
ap.add_argument("--sd", default="")
ap.add_argument("--headless", action="store_true")
ap.add_argument("--until", action="append", default=[])
ap.add_argument("--frames", type=int, default=30)
ap.add_argument("--out", type=int, default=0)
ap.add_argument("--do", action="append", default=[], help="actions of run.lua after the --until ones (key TEXT, pad NAME N, until TEXT, wait N)")
ap.add_argument("--shot")
ap.add_argument("--map", default=os.path.join(BUILD, "obj/kernel.map"))
ap.add_argument("--peek", action="append", default=[])
a = ap.parse_args()

# the lowest priority: MAME must not slow the desktop down (TZ_NICE=0 for none)
mame = ["nice", "-n", os.environ.get("TZ_NICE", "19"), MAME, "nes", "-cart", os.path.abspath(a.rom), "-skip_gameinfo",
        "-autoboot_script", os.path.join(HERE, "run.lua"),
        # the keys of the pad are changed by run.lua (the same as the Game Boy port): kept apart from
        # the user's own settings for "nes"
        "-cfg_directory", os.path.join(BUILD, "cfg")]
env = dict(os.environ, TZ_SD=os.path.abspath(a.sd) if a.sd else "", TZ_ACTS="")
if not a.headless:
    sys.exit(subprocess.call(mame + ["-window", "-nomaximize", "-resolution", "768x720", "-nokeepaspect", "-prescale", "3", "-nofilter"],
                             env=env))

def sym(name):
    for l in open(a.map):
        m = re.match(r"\s+([0-9A-F]{8})\s+" + name + r"\b", l)
        if m:
            return int(m.group(1), 16)
    sys.exit("run.py: %s is not in the map" % name)

acts = ["until " + t for t in a.until] + (["out %d" % a.out] if a.out else []) + a.do + ["wait %d" % a.frames]
with tempfile.TemporaryDirectory() as tmp:
    with open(tmp + "/acts", "w") as f:
        f.write("\n".join(acts) + "\n")
    env.update(TZ_ACTS=tmp + "/acts", TZ_TRACE=str(sym("_con_trace")), TZ_TOP=str(sym("con_top")),
               TZ_PEEK=" ".join(a.peek), TZ_SNAP="1" if a.shot else "",
               TZ_OVL=str(sym("ovl_cur")),
               TZ_KBD="%d %d %d" % (sym("_kbd_rx_buf"), sym("_kbd_rx_head"), sym("_kbd_rx_tail")),
               TZ_CON="%d %d %d" % (sym("con_buf"), sym("con_head"), sym("con_tail")))
    for k in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(k, None)                     # with a display, MAME (SDL) opens a window even with -video none
    extra = ["-snapshot_directory", a.shot] if a.shot else []
    r = subprocess.run(mame + ["-video", "none", "-sound", "none", "-nothrottle"] + extra,
                       env=env, capture_output=True, text=True, errors="replace",
                       timeout=int(os.environ.get("TZ_MAME_TIMEOUT", "600")))
out = r.stdout
if "@@END" not in out:
    sys.exit("run.py: MAME stopped early\n" + r.stdout[-2000:] + r.stderr[-2000:])
print(out[out.index("@@BEGIN") + 8:out.index("@@END")], end="")
