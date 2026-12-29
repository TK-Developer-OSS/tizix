#!/usr/bin/env python3
"""test_net_modem.py - the link of z80-z80pack: the net daemon, and the modem of python/cpmsim.py, on the original cpmsim.

The peer closing first (which stops an original cpmsim when it is its own connection), data that looks like the modem's
"NO CARRIER", "+++" in the data, a refused call, a daemon that is killed in the middle of a call, and no modem at all."""
import os, pty, select, socket, subprocess, sys, threading, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tzpaths

if tzpaths.ARCH != "z80-z80pack":
    sys.exit("z80-z80pack only")
TEXT = "".join("%03d the quick brown fox jumps over the lazy dog\r\n" % i for i in range(60)) \
     + "\r\nNO CARE\r\n\r\n\r\nNO CARRIE\r\r\nNO\r\n+++\r\nATH\r\nlast line\r\n"
got = []


def serve(ls):
    """first line of the caller: close = send TEXT and close; stay = send TEXT, then keep what comes until the end"""
    while True:
        try: c, _ = ls.accept()
        except OSError: return
        c.settimeout(20)
        b = b""
        try:
            while not b.endswith(b"\n"): b += c.recv(1)
            c.sendall(TEXT.encode())
            if b.startswith(b"stay"):
                b = b""
                while True:
                    d = c.recv(100)
                    if not d: break
                    b += d
                got.append(b)
        except OSError as e: got.append(repr(e).encode())
        c.close()


def start(cmd):
    global master, proc
    master, slave = pty.openpty()
    proc = subprocess.Popen(cmd, cwd=tzpaths.CPMSIM_CWD, stdin=slave, stdout=slave, stderr=slave, close_fds=True)
    os.close(slave)
    return until("]# ", 30)


def until(pat, timeout=15):
    buf, t0 = "", time.time()
    while time.time() - t0 < timeout and not buf.endswith(pat):
        if select.select([master], [], [], 0.05)[0]:
            try: buf += os.read(master, 4096).decode("latin-1").replace("\r", "")
            except OSError: break
    return buf


def key(s):
    for ch in s.encode():
        os.write(master, bytes([ch])); time.sleep(0.01)


def cmd(s, timeout=15):
    key(s + "\n")
    return until("]# ", timeout)


fails = 0


def check(name, ok, detail=""):
    global fails
    fails += not ok
    print("[%s] %s%s" % ("PASS" if ok else "FAIL", name, "" if ok else "  " + repr(detail)[-300:]), flush=True)


ls = socket.socket(); ls.bind(("127.0.0.1", 0)); ls.listen(4); port = ls.getsockname()[1]
threading.Thread(target=serve, args=(ls,), daemon=True).start()
want = TEXT.replace("\r", "")
try:
    start(tzpaths.CPMSIM_CMD)
    out = cmd("net &"); time.sleep(1.5)
    check("the daemon finds the modem", "no modem" not in out + cmd("pwd"), out)
    for n in (1, 2):
        key("telnet 127.0.0.1 %d\n" % port); until("quit)\n")
        key("close\n"); out = until("last line\n") + until("never", 1.0)
        check("call %d: all the data, and only the data" % n, out.replace("close\n", "", 1) == want, out)
        key("\x03"); check("call %d: cpmsim still runs" % n, until("]# ").endswith("]# "))
    out = cmd("netstat"); check("no connection is left", "tcp" not in out, out)
    key("telnet 127.0.0.1 %d\n" % port); until("quit)\n")
    key("stay\n"); until("last line\n"); key("a+b++c+++d\n"); time.sleep(0.5); key("\x03"); until("]# ")
    t0 = time.time()
    while not got and time.time() - t0 < 5: time.sleep(0.05)
    check("the guest's hangup reaches the peer, + in the data is data", got == [b"a+b++c+++d\r\n"], got)
    out = cmd("telnet 127.0.0.1 1"); check("a refused call fails", "connect failed" in out, out)
    key("telnet 127.0.0.1 %d\n" % port); until("quit)\n"); key("stay\n"); until("last line\n"); key("\x03")
    ps = until("]# ") + cmd("ps"); pid = [l.split()[0] for l in ps.split("\n") if " net" in l]
    key("telnet 127.0.0.1 %d\n" % port); until("quit)\n"); key("stay\n"); until("last line\n")
    os.kill(proc.pid, 0)
    cmd("\x03"); cmd("kill " + pid[0]); cmd("net &"); time.sleep(1.5)
    key("telnet 127.0.0.1 %d\n" % port); out = until("quit)\n"); key("close\n"); out += until("last line\n")
    check("a new daemon after kill", out.endswith("last line\n"), out)
finally:
    proc.kill(); proc.wait()
try:
    out = start(["./cpmsim", "-d", "disks"]); key("net &\n"); out = until("run`)\n", 5) + cmd("dig @127.0.0.1 a.test")
    check("without a modem: it says so, and cpmsim still runs", "no modem" in out and "no connection" in out and out.endswith("]# "), out)
finally:
    proc.kill(); proc.wait()
print("=== %s ===" % ("ALL PASS" if not fails else "%d FAIL" % fails))
sys.exit(1 if fails else 0)
