#!/usr/bin/env python3
"""test_z80_gb.py - end-to-end test of arch/z80-gb (Game Boy, MBC3 cartridge) on MAME (gameboy, no window).
  make ARCH=z80-gb DEVICE=mbc3a builds tizix.gb (the kernel + a FAT disk in the cartridge flash, written by diskio.c) and our
  boot ROM for MAME (arch/z80-gb/mbc3a/tools/bootrom.s, not Nintendo's), MAME boots it, the commands are typed on the soft keyboard (arch/z80-gb/mbc3a/tools/run.py --type) and everything the
  console was given is checked.
  MAME = the binary (default mame).
  Usage: python3 python/test_z80_gb.py"""
import os, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEV = os.path.join(ROOT, "arch/z80-gb/mbc3a")
subprocess.check_call(["make", "-s", "ARCH=z80-gb", "DEVICE=mbc3a"], cwd=ROOT,
                      stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

tests = [
    ("echo hello",             "hello"),
    ("echo abc | cat",         "abc"),
    ("ls /bin | wc",           "43"),
    ("cat /etc/rc",            "tizix startup"),
    ("hello",                  "Hello from C main!"),
    ("ps",                     "sh"),
    ("free",                   "blocks 1-4"),
    ("uname",                  "tizix"),
    ("echo hi > /root/t.txt",  None),          # the disk is written (the flash, a log of sectors: diskio.c)
    ("cat /root/t.txt",        "hi"),
    ("cp /etc/rc /root/r",     None),
    ("cat /root/r",            "tizix startup"),
    ("rm /root/r",             None),
    ("df",                     "total "),
    ("pwd",                    "/root"),
    ("a > /dev/null &",        None),          # a background job (prints A every 0.5 s, thrown away)
    ("ps",                     "2 rdy a"),
    ("kill 2",                 "killed 2"),
    ("ECHO X",                 "X"),           # typed on page ABC: the page switches and is drawn again
    ("echo #!",                "#!"),          # page #@!
    ("hwclock -s 202612021530", None),         # the MBC3 clock (and the system time) set
    ("date",                   "2026-12-02 15:3"),
    ("hwclock",                None),          # the system time read back from the clock
    ("date",                   "2026-12-02 15:3"),
    ("hwclock -s 2026",        "usage"),
    ("flashtst",               "prog rc=0"),     # flash.s: erase + program bank 96 (beyond the image) from RAM (flash.lua on MAME)
    ("echo back",              "back"),
    ("!vi /root/v.txt",        None),            # vi (runs from its ROM bank, the text buffer in the block): a file written
    ("!ihello gb{ESC}:wq",     None),            # typed in vi: not checked (no prompt)
    ("cat /root/v.txt",        "hello gb"),
]
args = [sys.executable, os.path.join(DEV, "tools/run.py"), os.path.join(DEV, "tizix.gb"), "--headless", "--transcript",
        "--type", "wait:100"]
for t, _ in tests:
    args += ["--type", t]
tests = [(t.lstrip("!"), w) for t, w in tests if not (t.startswith("!") and w is None)]
out = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=1800).stdout.decode(errors="replace")
# split the transcript at the prompts: "[/root]# <command>\n<output>"
parts = out.split("[/root]# ")
fail = 0
pos = 0
for line, want in tests:
    k = next((k for k in range(pos, len(parts)) if parts[k].startswith(line)), None)   # in order: ps comes twice
    seg = parts[k] if k is not None else None
    if k is not None:
        pos = k + 1
    ok = seg is not None and (want is None or want in seg[len(line):])
    print("%s  %s" % ("PASS" if ok else "FAIL", line))
    if not ok:
        fail += 1
        print(seg if seg is not None else out[-400:])
# the soft keyboard on the screen at the end (window rows "|..."): every key of the page that is shown, one arrow.
# Letters went missing when VRAM was written while the LCD was drawing (the transcript does not show that).
PAGES = [["abcdefghij", "klmnopqrst", "uvwxyz./-_", "1234567890"],
         ["ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ,:;'", "1234567890"],
         ["!\"#$%&()*+", "<=>?@[\\]^`", "{|}~      ", "1234567890"]]
NAMES = ["abc", "ABC", "#@!"]
win = [l[1:] for l in out.split("=== screen ===")[-1].splitlines() if l.startswith("|")]
ok = len(win) == 6 and win[0][15:18] in NAMES
if ok:
    page = PAGES[NAMES.index(win[0][15:18])]
    keys = ["".join(r[2 * x + 1] for x in range(10)) for r in win[1:5]]
    arrows = sum(r.count("\u25b6") for r in win[1:6])
    ok = keys == page and arrows == 1 and win[5].split() == ["SPC", "^C", "ESC", NAMES[(NAMES.index(win[0][15:18]) + 1) % 3]]
print("%s  soft keyboard drawn" % ("PASS" if ok else "FAIL"))
if not ok:
    fail += 1
    print(out.split("=== screen ===")[-1])
print("*** ALL PASS ***" if not fail else "*** %d FAIL ***" % fail)
sys.exit(1 if fail else 0)
