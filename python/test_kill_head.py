#!/usr/bin/env python3
"""test_kill_head.py - kill takes only the first block of a process (z80pack on cpmsim).

sh spans several 4KB blocks. `kill` on one of its later blocks used to free that block; the next
command was loaded over sh and the shell never came back. Now it answers "not running".
"""
import os
import pty
import re
import select
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tzpaths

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
    read_until("System Driver .. LOADED\n[/root]# ", 8.0)
    ps = run("ps")
    m = re.search(r"^(\d+) \S+ sh\b", ps, re.M)
    check("ps shows sh", bool(m), repr(ps))
    if m:
        head = int(m.group(1))
        heads = set(int(x) for x in re.findall(r"^(\d+) ", ps, re.M))
        later = head + 1
        check("the block after sh's first one is not a row of ps", later not in heads, repr(ps))
        out = run("kill %d" % later)
        check("kill on a later block of sh is refused", "not running" in out and "killed" not in out, repr(out))
        out = run("echo alive")
        check("sh still runs", "alive" in out, repr(out))
        out = run("ps")
        check("sh is still in ps", re.search(r"^%d \S+ sh\b" % head, out, re.M) is not None, repr(out))
finally:
    proc.kill()
    proc.wait()

print("RESULT: %s" % ("ALL PASS" if fails == 0 else "%d FAILED" % fails))
sys.exit(1 if fails else 0)
