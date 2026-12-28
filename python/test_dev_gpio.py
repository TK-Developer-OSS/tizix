#!/usr/bin/env python3
# test_dev_gpio.py - /dev/gpio, /dev/gpio/N(PLAT_GPIODEV: esp32-wroom-32e / esp32-s3。pico と同じ src/gpiodev.c)
#
#   使い方: python3 python/test_dev_gpio.py [esp32-s3|esp32-wroom-32e]
#   QEMU でも実機(TIZIX_HW)でも回る。QEMU は GPIO を真似ないので、値の書き読みは実機のときだけ見る。
#     ・/dev に gpio が居る
#     ・cat /dev/gpio の一覧が途中で切れない(外部 cat は小分けに読む)
#     ・守るピン(flash / コンソール)と無いピンは断る。> /dev/gpio と > /dev/gpio/N の両方
#     ・ls /dev/gpio がピン番号を並べる、/dev/gpioN(古い形)は無い
#     ・(実機)書いて読む、toggle、in up / in down
import os
import re
import sys
import pty
import time
import select
import subprocess

os.environ["TIZIX_ARCH"] = sys.argv[1] if len(sys.argv) > 1 else "esp32-s3"
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tzpaths

HW = bool(os.environ.get("TIZIX_HW"))

master, slave = pty.openpty()
proc = subprocess.Popen(
    tzpaths.CPMSIM_CMD, cwd=tzpaths.CPMSIM_CWD,
    stdin=slave, stdout=slave, stderr=slave, close_fds=True,
)
os.close(slave)


def read_until(pat, timeout=8.0):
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
    return buf.decode("latin-1", "replace")


def run(cmd, timeout=10.0):
    os.write(master, (cmd + "\r").encode())
    out = read_until("]# ", timeout).replace("\r", "")
    print("$ " + cmd + "\n" + out)
    return out


fails = 0

def check(name, cond, detail=""):
    global fails
    print(("[PASS] " if cond else "[FAIL] ") + name + ("" if cond else "  " + repr(detail)))
    if not cond:
        fails += 1


S3 = tzpaths.ARCH == "esp32-s3"
NPINS = 31 if S3 else 26           # 一覧に出るピンの数(pin_check が通るもの)
FLASH_PIN = 30 if S3 else 6
UART_PIN = 43 if S3 else 1
NO_PIN = 23 if S3 else 20
IO = 4

boot = read_until("]# ", 30.0)
check("boot prompt", boot.endswith("]# "), boot[-80:])

out = run("ls /dev")
check("/dev/gpio がディレクトリとして出る", re.search(r"^gpio/$", out, re.M) is not None, out)

out = run("ls /dev/gpio")
names = re.findall(r"^(\d+)\s", out, re.M)
check("ls /dev/gpio がピンを並べる(%d 本)" % NPINS, len(names) == NPINS and str(IO) in names, out)
check("ls /dev/gpio に守るピンは出ない", str(FLASH_PIN) not in names and str(UART_PIN) not in names, out)
out = run("cat /dev/gpio%d" % IO)
check("古い形 /dev/gpioN は無い", "cannot open" in out or "No such" in out or "not found" in out, out)
out = run("cat /dev/gpio")
rows = re.findall(r"^\d+\s+(?:in |out)\s+[01]$", out, re.M)
check("一覧の見出し", "pin  dir  val" in out, out)
check("一覧が切れない(%d ピン)" % NPINS, len(rows) == NPINS, out)

out = run("echo %d 1 > /dev/gpio" % FLASH_PIN)
check("flash のピンは断る", "(refused)" in out and "flash" in out, out)
out = run("echo 1 > /dev/gpio/%d" % UART_PIN)
check("コンソールのピンは断る", "console UART (refused)" in out, out)
out = run("cat /dev/gpio/%d" % NO_PIN)
check("無いピン", "no such GPIO" in out, out)
out = run("echo bogus > /dev/gpio/%d" % IO)
check("使い方", "usage:" in out, out)

if HW:
    def val(p):
        o = run("cat /dev/gpio/%d" % p)
        m = re.search(r"^([01])$", o, re.M)
        return m.group(1) if m else o
    run("echo 1 > /dev/gpio/%d" % IO)
    check("(実機)1 を書いて読む", val(IO) == "1")
    run("echo toggle > /dev/gpio/%d" % IO)
    check("(実機)toggle", val(IO) == "0")
    run("echo %d 1 > /dev/gpio" % IO)
    check("(実機)/dev/gpio に PIN 付きで書く", val(IO) == "1")
    run("echo in up > /dev/gpio/%d" % IO)
    check("(実機)in up は 1(何もつないでいないピン)", val(IO) == "1")
    run("echo in down > /dev/gpio/%d" % IO)
    check("(実機)in down は 0", val(IO) == "0")
    run("echo in > /dev/gpio/%d" % IO)

proc.kill()
print("RESULT: " + ("PASS" if fails == 0 else "FAIL (%d)" % fails))
sys.exit(1 if fails else 0)
