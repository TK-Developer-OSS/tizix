#!/usr/bin/env python3
# test_subcore.py - tzsh -b(#421)。esp32-s3 はスクリプトを 2 つ目のコアで回す(arch/esp32-s3/subcore.c)。
#
#   使い方: python3 python/test_subcore.py [esp32-s3|esp32-wroom-32e]
#   QEMU の S3 は 2 つ目のコアを真似ないので、tzsh -b はメインコアの裏のプロセスとして走る(黙って)。
#   どちらでも同じ結果になることを見る。実機(TIZIX_HW)では 2 つ目のコアで走り、速さも出す。
#     ・すぐプロンプトに戻り、裏で終わる(/dev・ファイル・外部コマンド ls を含む)
#     ・カウントの結果が正しい($1 も壊れていない)
#     ・システムコールをしないループを kill できる。そのあとまた tzsh -b が使える
#     ・2 本目の tzsh -b(サブコア使用中)もメインコアで走って終わる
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
    print(("[PASS] " if cond else "[FAIL] ") + name + ("" if cond else "  " + repr(detail)[:400]))
    if not cond:
        fails += 1


def wait_file(path, want, timeout):
    """cat を繰り返して path に want が出るまで待つ。(出たか, かかった秒, 最後の出力)"""
    t0 = time.time()
    out = ""
    while time.time() - t0 < timeout:
        out = run("cat " + path)
        if want in out:
            return True, time.time() - t0, out
        time.sleep(0.3)
    return False, time.time() - t0, out


def tzsh_slots():
    return re.findall(r"^(\d+) \S+ tzsh -B", run("ps"), re.M)


boot = read_until("]# ", 30.0)
check("boot prompt", boot.endswith("]# "), boot[-80:])
run("rm /sub.out")

# 裏で /dev・ファイル・外部コマンド
t0 = time.time()
out = run("tzsh -b /usr/share/tzsh/sub_dev.sh")
check("tzsh -b はすぐ戻る", time.time() - t0 < 5.0 and "tzsh" not in out.split("\n", 1)[-1], out)
ok, _, out = wait_file("/sub.out", "dev 10", 30.0)
check("裏のスクリプトが /dev に 20 回書いて終わる", ok, out)
check("裏から外部コマンド(ls /etc > /sub.ls)", "rc" in run("cat /sub.ls"))
time.sleep(0.5)
check("終わったら tzsh は残らない", tzsh_slots() == [])

# 速さと結果(メインコアの前景と比べる)
N = 3000 if HW else 300
run("rm /sub.out")
t0 = time.time()
run("tzsh /usr/share/tzsh/sub_count.sh %d" % N, timeout=120.0)
t_fg = time.time() - t0
check("前景のカウント", "count %d [%d]" % (N, N) in run("cat /sub.out"))
run("rm /sub.out")
t0 = time.time()
run("tzsh -b /usr/share/tzsh/sub_count.sh %d" % N)
ok, _, out = wait_file("/sub.out", "count %d [%d]" % (N, N), 120.0)
t_bg = time.time() - t0
check("tzsh -b のカウント", ok, out)
print("  count %d: foreground %.2fs, tzsh -b %.2fs (the -b one includes polling)" % (N, t_fg, t_bg))

# システムコールをしないループを kill、そのあとまた使える
run("rm /sub.out")
run("tzsh -b /usr/share/tzsh/sub_spin.sh")
ok, _, out = wait_file("/sub.out", "spin", 20.0)
check("回り続けるスクリプトが動いている", ok, out)
sl = tzsh_slots()
check("ps に tzsh -B が見える", len(sl) == 1, sl)
# 使用中にもう 1 本(サブコアが塞がっていればメインコアで)
run("rm /sub.out")
run("tzsh -b /usr/share/tzsh/sub_count.sh 50")
ok, _, out = wait_file("/sub.out", "count 50 [50]", 60.0)
check("2 本目の tzsh -b も終わる", ok, out)
for n in tzsh_slots():
    run("kill " + n)
time.sleep(0.5)
check("kill で止まる", tzsh_slots() == [])
run("rm /sub.out")
run("tzsh -b /usr/share/tzsh/sub_count.sh 100")
ok, _, out = wait_file("/sub.out", "count 100 [100]", 60.0)
check("kill のあとまた tzsh -b が使える", ok, out)
check("シェルはまだ応える", "BLK" in run("ps"))

proc.kill()
print("RESULT: " + ("PASS" if fails == 0 else "FAIL (%d)" % fails))
sys.exit(1 if fails else 0)
