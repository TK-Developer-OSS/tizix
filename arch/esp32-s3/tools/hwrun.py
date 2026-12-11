#!/usr/bin/env python3
"""hwrun.py - reset the board through the USB serial and type commands (real-hardware qrun.py)

    hwrun.py [-p PORT] [-t SEC] [-n] CMD...

  Resets with RTS (EN) while DTR keeps IO0 high (normal boot), waits for the
  prompt ("# "), then types each CMD and waits for the next prompt.
  -n: do not reset, just attach.  "RAW:" arguments are sent as is (escapes
  like \\r \\x1b \\x03 understood), followed by a 1 s pause.
"""
import sys
import time

import serial


def main():
    args = sys.argv[1:]
    port, tmo, reset = "/dev/ttyACM0", 8.0, True
    while args and args[0].startswith("-"):
        o = args.pop(0)
        if o == "-p":
            port = args.pop(0)
        elif o == "-t":
            tmo = float(args.pop(0))
        elif o == "-n":
            reset = False
        else:
            sys.exit(__doc__)
    s = serial.Serial(port, 115200, timeout=0.05)
    buf = bytearray()

    def pump(t):
        end = time.time() + t
        while time.time() < end:
            buf.extend(s.read(4096))

    def wait_prompt(start, t):
        end = time.time() + t
        while time.time() < end:
            buf.extend(s.read(4096))
            if b"# " in buf[start:]:
                pump(0.2)
                return True
        return False

    if reset:
        s.dtr = False
        s.rts = True
        time.sleep(0.1)
        s.rts = False
    t0 = time.time()
    ok = wait_prompt(0, 15)
    print("[boot %.1fs prompt=%s]" % (time.time() - t0, ok))
    for c in args:
        start = len(buf)
        t1 = time.time()
        if c.startswith("RAW:"):
            s.write(c[4:].encode().decode("unicode_escape").encode("latin-1"))
            pump(1.0)
            print("[%r sent]" % c)
            continue
        for ch in (c + "\r").encode():
            s.write(bytes([ch]))
            time.sleep(0.005)
        ok = wait_prompt(start + len(c), tmo)
        print("[%r %.2fs prompt=%s]" % (c, time.time() - t1, ok))
    pump(0.3)
    sys.stdout.write("---- console ----\n" + buf.decode("latin-1").replace("\r", "") + "\n")


if __name__ == "__main__":
    main()
