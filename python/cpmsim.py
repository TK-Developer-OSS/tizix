#!/usr/bin/env python3
"""cpmsim.py - start z80pack's cpmsim (the original, not modified) with a modem on its client socket.

  usage: cd arch/z80-z80pack; python3 ../../python/cpmsim.py [options of cpmsim]       ("-d disks" when there are none)

cpmsim connects its client socket (ports 50 / 51) to the one address in conf/net_client.conf and stops the CPU when that
connection fails or ends.  So the other end is always this program: a Hayes modem (python/at_modem.py) that dials for the
guest, "ATDT host:port", and never hangs up on cpmsim itself.  user/net.c is the guest's side.

cpmsim finds ./conf only in its current directory.  It therefore runs in a temporary directory with that file, and the
port is a free one, so several can run at once.  This process becomes cpmsim (exec): signals and the exit status are
cpmsim's.  The modem runs in a process of its own and ends, with the directory, when cpmsim does.

  TIZIX_MODEM_LOG=FILE   what the modem does"""
import os, select, shutil, socket, sys, tempfile, threading

HERE = os.path.dirname(os.path.abspath(__file__))


class Line:
    """The socket to cpmsim, for at_modem.Session.  The guest writes byte by byte, so "+++" (the escape) may come in
    pieces or behind the last data: hold it back until nothing has followed it for a moment, then hand it over alone."""

    def __init__(self, sock):
        self.sock, self.next = sock, b""
        self.sendall, self.close = sock.sendall, sock.close

    def recv(self, n):
        if self.next:
            d, self.next = self.next, b""
            return d
        d = self.sock.recv(n)
        while d.endswith(b"+") and select.select([self.sock], [], [], 0.15)[0]:
            more = self.sock.recv(n)
            if not more:
                return d
            d += more
        if d.endswith(b"+++") and len(d) > 3:
            d, self.next = d[:-3], b"+++"
        return d


def modem(srv, alive, tmp):
    """until cpmsim has gone: the other end of the pipe `alive` is open only there"""
    os.setsid()                                     # Ctrl+C and Ctrl+\ on the terminal are for cpmsim
    log = os.open(os.environ.get("TIZIX_MODEM_LOG") or os.devnull, os.O_WRONLY | os.O_CREAT | os.O_APPEND, 0o644)
    null = os.open(os.devnull, os.O_RDONLY)
    os.dup2(null, 0); os.dup2(log, 1); os.dup2(log, 2)
    sys.path.insert(0, HERE)
    sys.dont_write_bytecode = True
    import at_modem
    at_modem.Session.DIAL_TIMEOUT = 4               # net_connect() in the guest waits 5 seconds
    at_modem.Session.FAKE_TIME = False

    def serve():
        while True:
            c, addr = srv.accept()
            c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            at_modem.handle_client(Line(c), addr)
            sys.stdout.flush()
    threading.Thread(target=serve, daemon=True).start()
    os.read(alive, 1)
    sys.stdout.flush()
    shutil.rmtree(tmp, ignore_errors=True)
    os._exit(0)


def main():
    cwd = os.getcwd()
    sim = os.path.join(cwd, "cpmsim")
    if not os.access(sim, os.X_OK):
        sys.exit("cpmsim.py: no cpmsim in %s (make sims)" % cwd)
    args = sys.argv[1:] or ["-d", "disks"]
    for i, a in enumerate(args[:-1]):               # the current directory changes
        if a in ("-d", "-x"):
            args[i + 1] = os.path.abspath(args[i + 1])
    srv = socket.socket()
    srv.bind(("127.0.0.1", 0))
    srv.listen(1)
    tmp = tempfile.mkdtemp(prefix="tizix-cpmsim-")
    os.mkdir(os.path.join(tmp, "conf"))
    with open(os.path.join(tmp, "conf", "net_client.conf"), "w") as f:
        f.write("1 127.0.0.1 %d\n" % srv.getsockname()[1])
    r, w = os.pipe()
    if os.fork() == 0:                              # twice, so that cpmsim has no child it does not know
        if os.fork() == 0:
            os.close(w)
            modem(srv, r, tmp)
        os._exit(0)
    os.wait()
    os.close(r)
    srv.close()
    os.set_inheritable(w, True)
    os.environ["PATH"] = cwd + ":" + os.environ.get("PATH", "")     # for `receive`, which cpmsim starts
    os.chdir(tmp)
    os.execv(sim, ["cpmsim"] + args)


if __name__ == "__main__":
    main()
