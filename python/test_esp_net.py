#!/usr/bin/env python3
"""test_esp_net.py - the WiFi path of z80-tkboard, end to end on tzemu.

  tizix (user/netesp.c) - bit-banged UART on port 0x80 - the ESP8266 inside tzemu - TCP - this script

  1. `net &`                   the link to the ESP (AT / ATE0 / AT+UART_CUR / AT+CIPMUX=0)
  2. `wifi AT+GMR`             an AT command passed through
  3. `telnet 127.0.0.1 61100`  AT+CIPSTART, +IPD in, AT+CIPSEND out

usage: python3 python/test_esp_net.py
"""
import os
import pty
import select
import socket
import subprocess
import sys
import threading
import time

os.environ["TIZIX_ARCH"] = "z80-tkboard"
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tzpaths                                          # noqa: E402

TARGET_PORT = 61100             # above 32767: a port is not a signed 16-bit number
PONG = b"PONG-FROM-HOST\n"

got_from_guest = []


def target_server(stop):
    """tzemu の ESP が CIPSTART で繋いでくる相手。繋がったら PONG を送り、
    以後ゲストから届いたバイト列を got_from_guest へ溜める。"""
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("127.0.0.1", TARGET_PORT))
    srv.listen(4)
    srv.settimeout(0.5)
    while not stop.is_set():
        try:
            cs, _ = srv.accept()
        except socket.timeout:
            continue
        except OSError:
            break
        print(f"[target] 接続あり → {PONG!r} を送る")
        try:
            cs.sendall(PONG)
        except OSError:
            pass
        cs.settimeout(0.5)
        while not stop.is_set():
            try:
                d = cs.recv(256)
            except socket.timeout:
                continue
            except OSError:
                break
            if not d:
                break
            print(f"[target] ゲストから受信: {d!r}")
            got_from_guest.append(d)
        cs.close()
    srv.close()


def main():
    stop = threading.Event()
    t = threading.Thread(target=target_server, args=(stop,), daemon=True)
    t.start()

    master, slave = pty.openpty()
    proc = subprocess.Popen(tzpaths.CPMSIM_CMD, cwd=tzpaths.CPMSIM_CWD,
                            stdin=slave, stdout=slave, stderr=slave,
                            close_fds=True)
    os.close(slave)

    buf_all = bytearray()

    def pump(pattern, timeout):
        local = bytearray()
        t0 = time.time()
        while time.time() - t0 < timeout:
            r, _, _ = select.select([master], [], [], 0.2)
            if r:
                try:
                    c = os.read(master, 4096)
                except OSError:
                    return bytes(local), False
                if not c:
                    return bytes(local), False
                local += c
                buf_all.extend(c)
                sys.stdout.write(c.decode("latin-1", "replace"))
                sys.stdout.flush()
                if pattern and pattern in local:
                    return bytes(local), True
        return bytes(local), False

    def seen(pat):
        """改行を無視して全出力から照合する。telnet は接続後、コマンド行に
        残った改行を「入力」として読み、相手へ送りつつローカルにもエコーする
        ── 受信文字列の途中に改行が 1 個挟まって見えるのはその副作用で、
        ゲスト側のバグではない(2026-09-21 に FAIL 3 として一度踏んだ)。"""
        flat = bytes(buf_all).replace(b"\r", b"").replace(b"\n", b"")
        return pat.replace(b"\r", b"").replace(b"\n", b"") in flat

    results = {}
    try:
        pump(b"]# ", 40.0)

        print("\n--- net & ---")
        os.write(master, b"net &\r")
        pump(b"ESP link ok", 25.0)
        results["1. net & で ESP とリンク"] = seen(b"ESP link ok")

        print("\n--- wifi AT+GMR ---")
        os.write(master, b"wifi AT+GMR\r")
        pump(b"(tzemu)", 25.0)
        results["2. wifi の AT パススルー"] = seen(b"(tzemu)")

        print(f"\n--- telnet 127.0.0.1 {TARGET_PORT} ---")
        os.write(master, b"telnet 127.0.0.1 %d\r" % TARGET_PORT)
        pump(b"PONG-FROM-HOST", 40.0)
        results["3. +IPD 受信(PONG)"] = seen(b"PONG-FROM-HOST")

        os.write(master, b"HELLO-FROM-TIZIX\r")
        t0 = time.time()
        while time.time() - t0 < 20.0:
            pump(None, 0.5)
            # 受信は連結して見る。net は TX リングにその時あった分だけを 1 回の
            # AT+CIPSEND で送るので、負荷によっては 2 回に分かれて届く(回帰の中で
            # それで FAIL した。単独では 1 回で届くことが多い)。
            if b"HELLO-FROM-TIZIX" in b"".join(got_from_guest):
                break
        results["4. AT+CIPSEND 送信"] = (
            b"HELLO-FROM-TIZIX" in b"".join(got_from_guest))

        os.write(master, b"\x03")
        pump(b"# ", 10.0)
    finally:
        try:
            proc.terminate()
        except Exception:
            pass
        stop.set()

    print("\n================ 結果 ================")
    allok = True
    for k, v in results.items():
        print(f"  {'PASS' if v else 'FAIL'}  {k}")
        allok = allok and v
    print("======================================")
    print("*** ALL PASS ***" if allok else "*** FAIL あり ***")
    return 0 if allok else 1


if __name__ == "__main__":
    sys.exit(main())
