#!/usr/bin/env python3
"""test_kill_blocks.py - the blocks of a process stopped with Ctrl+C can be used again.

  usage: python3 python/test_kill_blocks.py [z80-z80pack|z80-tkboard|m68k-mega] (default z80-z80pack)

Ctrl+C clears only the first block of the process on z80; the others (vi has several) stayed taken,
and after one or two rounds vi did not start any more: "no free block" (#265).
"""
import os
import pty
import re
import select
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
if len(sys.argv) > 1:
    os.environ["TIZIX_ARCH"] = sys.argv[1]
import tzpaths

if os.environ.get("TIZIX_ARCH", "z80-z80pack") == "z80-z80pack":
    tzpaths.wait_disk_ready(tzpaths.DRIVEB)
master, slave = pty.openpty()
proc = subprocess.Popen(tzpaths.CPMSIM_CMD, cwd=tzpaths.CPMSIM_CWD,
                        stdin=slave, stdout=slave, stderr=slave, close_fds=True)
os.close(slave)


def read_until(pat, timeout=4.0):
    buf = b""
    t0 = time.time()
    while time.time() - t0 < timeout:
        r, _, _ = select.select([master], [], [], 0.1)
        if master in r:
            try:
                c = os.read(master, 4096)
            except OSError:
                break
            if not c:
                break
            buf += c
            if pat.encode() in buf:
                break
    return buf.decode("latin-1", "replace").replace("\r", "")


def run(cmd):
    os.write(master, (cmd + "\n").encode())
    out = read_until("]# ")
    return out.split("\n", 1)[1] if "\n" in out else ""    # drop the echoed command line


fails = 0


def check(name, ok, detail=""):
    global fails
    print("%s %s %s" % ("PASS" if ok else "FAIL", name, detail))
    if not ok:
        fails += 1


try:
    read_until("[/root]# ", 15.0)
    for i in range(5):
        os.write(master, b"vi /etc/rc\n")
        out = read_until("\x1b[1;1H", 3.0)            # the screen is drawn; vi has no prompt to wait for
        started = "~" in out
        for _ in range(20):                          # vi polls the console too and may take a Ctrl+C itself
            os.write(master, b"\x03")
            end = read_until("^C\n[/root]# ", 0.5)
            if "]# " in end:
                break
        check("vi, round %d" % (i + 1), started and "]# " in end, repr(out[-60:]))
    out = run("echo alive")
    check("sh still runs", out.startswith("alive\n"), repr(out))
    ps = run("ps")
    check("only sh is left", len(re.findall(r"^\d+ ", ps, re.M)) <= 3 and " vi" not in ps, repr(ps))
finally:
    proc.kill()
    proc.wait()

print("RESULT: %s" % ("ALL PASS" if fails == 0 else "%d FAILED" % fails))
sys.exit(1 if fails else 0)
