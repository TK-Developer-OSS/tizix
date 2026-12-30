#!/usr/bin/env python3
"""hwbridge.py - the Linux counterpart of arch/esp32-wroom-32e/tools/hwbridge.ps1

    hwbridge.py [-p SERIAL] TCPPORT [HOST]

  Connects to python/hwrelay.py (started by a test with TIZIX_HW=TCPPORT),
  resets the board (RTS = EN, DTR low keeps IO0 high) and passes bytes both
  ways until the test closes the socket, then waits for the next connection.
  Bytes towards the board are paced (the console reads one at a time).
"""
import select
import socket
import sys
import time

import serial


def main():
    args = sys.argv[1:]
    port = "/dev/ttyACM0"
    if args and args[0] == "-p":
        args.pop(0)
        port = args.pop(0)
    if not args:
        sys.exit(__doc__)
    tcp = int(args[0])
    host = args[1] if len(args) > 1 else "127.0.0.1"
    sp = serial.Serial(port, 115200, timeout=0)
    sp.dtr = False
    while True:
        try:
            c = socket.create_connection((host, tcp), timeout=1)
        except OSError:
            time.sleep(0.3)
            continue
        c.setblocking(False)
        sp.reset_input_buffer()
        sp.rts = True
        time.sleep(0.12)
        sp.rts = False
        try:
            while True:
                r, _, _ = select.select([c, sp.fileno()], [], [], 0.05)
                if sp.fileno() in r:
                    d = sp.read(4096)
                    if d:
                        c.sendall(d)
                if c in r:
                    d = c.recv(4096)
                    if not d:
                        break
                    for ch in d:
                        sp.write(bytes([ch]))
                        time.sleep(0.003)
        except OSError:
            pass
        c.close()


if __name__ == "__main__":
    main()
