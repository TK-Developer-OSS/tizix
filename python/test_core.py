#!/usr/bin/env python3
"""test_core.py - the newer CORE commands (arch/packages.mk) against GNU coreutils on the host, and the DNS commands of NET
against a small name server in this script (TCP; nothing leaves the machine).

  usage: TIZIX_ARCH=z80-tkboard python3 python/test_core.py [NAME...]     only the tests of these commands

The input files are written into /root of the FAT image with mtools before the simulator starts.  Commands that are not
on the disk (PACKAGES / PKG_EXCLUDE) are skipped.  Text only: the console is the way out."""
import os, pty, random, re, select, shutil, socket, struct, subprocess, sys, tempfile, threading, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tzpaths

env = dict(os.environ, MTOOLS_SKIP_CHECK="1", LC_ALL="C")
DSK = tzpaths.DRIVEB + ("@@1048576" if tzpaths.ARCH.startswith("esp32") else "")    # the FAT inside the flash image
only = set(sys.argv[1:]) - {tzpaths.ARCH}      # run_regress.sh passes the machine as an argument

tmp = tempfile.TemporaryDirectory()
os.chdir(tmp.name)
rnd = random.Random(1)
words = "the quick brown fox jumps over a lazy dog and runs away from it all".split()
files = {
    "t.txt": "the quick  brown\tfox\n\njumps over\tthe lazy dog and then some more words to wrap the line around\n\n\nend of it\n",
    "n.txt": "".join("%d %s\n" % (rnd.randrange(-500, 5000), rnd.choice(words)) for _ in range(150)),
    "neg": "3\n-1\n10\n2\n2\n-5\n007\n", "ca": "b\nA\na\nB\na\n", "c1": "a\nb\nc\n", "c2": "b\nc\nd\n",
    "j1": "a 1\nb 2\nd 4\n", "j2": "a x\nb y\nb z\nc w\n", "ts": "a b\nb c\nc d\n",
    "sp.txt": "        eight\n    four\n a       b  c\n", "big": "".join("line %d of a file that is longer than 64 KB\n" % i for i in range(1700)), "r.bin": bytes(rnd.randrange(256) for _ in range(700)).decode("latin-1"),
}
for n, d in files.items():
    open(n, "wb").write(d.encode("latin-1"))
subprocess.run(["base64", "t.txt"], stdout=open("t64", "wb")); subprocess.run(["base32", "t.txt"], stdout=open("t32", "wb"))
for n in list(files) + ["t64", "t32"]:
    subprocess.run(["mcopy", "-o", "-i", DSK, n, "::root/" + n], env=env, check=True)
subprocess.run(["mdel", "-i", DSK, "::etc/hostname"], env=env, stderr=subprocess.DEVNULL)      # left by a run that was stopped
have = {l.split("/")[-1].split(".")[0].lower() for l in
        subprocess.run(["mdir", "-b", "-i", DSK, "::bin"], env=env, capture_output=True, text=True).stdout.split()}

# guest command line [, host command line when it differs]
T = """basename /a/b.c .c|basename a/|dirname /a/b/|dirname a|logname;echo root|yes x;SKIP
seq 5|seq 2 9|seq 10 -3 0|seq -2 2|seq 2 -2 -4|seq -s , 4|factor 1 97 65536 4294967291 1000003
base64 t.txt|base64 r.bin|base64 -w 20 t.txt|base64 -d t64|base32 t.txt|base32 r.bin|base32 -d t32
cksum t.txt r.bin|sum t.txt|sum r.bin|md5sum t.txt n.txt|sha1sum t.txt r.bin
od t.txt|od -c t.txt|od -x r.bin|od -A n -t x1 r.bin|od -t d1 -N 40 r.bin
nl t.txt|nl -ba t.txt|expand t.txt|expand -t 4 t.txt|unexpand sp.txt|unexpand -a sp.txt
fold -w 20 t.txt|fold -s -w 30 t.txt|fmt -w 30 t.txt;SKIP
cut -c 1-5,8 t.txt|cut -d o -f 2- t.txt|cut -c3 n.txt|paste c1 j1|paste -d , c1 j1 c2|paste -s c1|comm c1 c2|comm -12 c1 c2
join j1 j2|tsort ts|tac c1|tac n.txt|sort n.txt|sort -r n.txt|sort -n neg|sort -nr n.txt|sort -u ca|sort -f ca
expr 2 + 3 * 4;expr 2 + 3 '*' 4|expr ( 2 + 3 ) * 4;expr '(' 2 + 3 ')' '*' 4|expr 7 / -2|expr 7 % 3|expr -3 lt 2;expr -3 '<' 2|expr a = a|expr 3 lt 10;expr 3 '<' 10
printf %s-%5d_%05d_%x_%o\\n a 42 -13 255 8;printf '%s-%5d_%05d_%x_%o\\n' a 42 -13 255 8|printf %d_%u_%x\\n -100000 4000000000 305419896;printf '%d_%u_%x\\n' -100000 4000000000 305419896|printf %s\\n x y z;printf '%s\\n' x y z
cat t.txt | tr a-z A-Z|cat t.txt | tr -d aeiou|cat t.txt | tr -s a-z x|cat t.txt | tr [:lower:] [:upper:]
cat n.txt | sort -n|cat n.txt | tac|cat t.txt | od -c|cat n.txt | cut -c 1-3 | sort | uniq|tr a-z A-Z < t.txt
sum big|cksum big|md5sum big|sha1sum big|cat t.txt | md5sum|cat c1 c2|cat t.txt | base64|cat c1 | nl|seq 3 | tac|cat n.txt | sort | head -3|cat n.txt | sort | tail -2|cat n.txt | sort | tail -3 | wc;echo 3 6 $(sort n.txt | tail -3 | wc -c)""".replace("\n", "|||")
tests = []
for grp in T.split("|||"):
    for t in re.split(r"(?<! )\|(?! )", grp):
        g, _, h = t.partition(";")
        tests.append((g, h or g))

master, slave = pty.openpty()
proc = subprocess.Popen(tzpaths.CPMSIM_CMD, cwd=tzpaths.CPMSIM_CWD, stdin=slave, stdout=slave, stderr=slave, close_fds=True)
os.close(slave)


def until(pat, timeout):
    buf, t0 = b"", time.time()
    while time.time() - t0 < timeout:
        if select.select([master], [], [], 0.1)[0]:
            try: c = os.read(master, 4096)
            except OSError: break
            buf += c
            if buf.endswith(pat): break
    return buf


def run(cmd, timeout=60):
    for ch in cmd.encode() + b"\n":             # one by one: the guest polls its console
        os.write(master, bytes([ch])); time.sleep(0.002)
    r = until(b"]# ", timeout).decode("latin-1").replace("\r", "")
    return "\n".join(r.split("\n")[1:-1])


fails = done = 0


def check(name, ok, got, want=""):
    global fails, done
    done += 1
    if not ok: fails += 1
    print("[%s] %s" % ("OK " if ok else "FAIL", name) + ("" if ok else "\n   got  %r\n   want %r" % (got[:300], want[:300])), flush=True)


def rdn(c, n):
    b = b""
    while len(b) < n:
        d = c.recv(n - len(b))
        if not d: raise OSError("closed")
        b += d
    return b


def dns_server(srv):
    """answers every question: A = 10.1.2.3, MX, PTR, and NXDOMAIN for nosuch.*; one TXT that is longer than the ring"""
    while True:
        try: c, _ = srv.accept()
        except OSError: return
        with c:
            c.settimeout(1)                      # then the server hangs up, as real ones do after a while
            try:
                n = struct.unpack(">H", rdn(c, 2))[0]
                q = rdn(c, n)
                i = 12
                while q[i]: i += q[i] + 1
                name, typ = q[12:i], struct.unpack(">H", q[i + 1:i + 3])[0]
                data = {1: [b"\x0a\x01\x02\x03", b"\x0a\x01\x02\x04"], 15: [b"\0\x0a\x04mail\xc0\x0c"], 12: [b"\x03foo\x04test\0"],
                        16: [b"\xc8" + b"0123456789" * 20]}.get(typ, [])
                nx = name.startswith(b"\x06nosuch")
                if nx: data = []
                r = q[:2] + (b"\x81\x83" if nx else b"\x81\x80") + struct.pack(">HHHH", 1, len(data), 0, 0) + q[12:i + 5]
                for d in data: r += b"\xc0\x0c" + struct.pack(">HHIH", typ, 1, 300, len(d)) + d
                c.sendall(struct.pack(">H", len(r)) + r)
                c.recv(1)
            except (OSError, struct.error): pass


try:
    boot = until(b"]# ", 30)
    if not boot.endswith(b"]# "): print(boot); sys.exit("no prompt")
    for g, h in tests:
        cmds = [x.split()[0] for x in g.split("|")]
        if h == "SKIP" or any(c not in have for c in cmds) or (only and not only & set(cmds)): continue
        want = subprocess.run(h, shell=True, env=env, capture_output=True).stdout.decode("latin-1").rstrip("\n")
        t0 = time.time(); got = run(g).rstrip("\n")
        # terminals: the guest prints control characters as they are; compare them that way
        check("%-44s %4.1fs" % (g, time.time() - t0), got == want.replace("\r", ""), got, want)
    if "fmt" in have and (not only or "fmt" in only):
        got = run("fmt -w 30 t.txt")
        check("fmt", all(len(l) <= 30 for l in got.split("\n")) and got.split() == files["t.txt"].split(), got)
    if "shuf" in have and (not only or "shuf" in only):
        got = run("shuf n.txt"); check("shuf", sorted(got.split("\n")) == sorted(files["n.txt"].split("\n")[:-1]) and got + "\n" != files["n.txt"], got)
    if "split" in have and (not only or "split" in only):
        run("split -l 60 n.txt zz"); got = run("cat zzaa zzab zzac"); check("split", got + "\n" == files["n.txt"], got, files["n.txt"])
        run("unlink zzaa"); run("rm zzab"); run("rm zzac"); check("unlink", "zzaa" not in run("ls"), "")
    if "mktemp" in have and (not only or "mktemp" in only):
        got = run("mktemp"); check("mktemp", re.fullmatch(r"tm[a-p]{6}", got) is not None and got in run("ls").lower(), got); run("rm " + got)
    if "stat" in have and (not only or "stat" in only):
        got = run("stat r.bin"); check("stat", "Size: 700  Blocks: 2" in got, got)
    if "yes" in have and (not only or "yes" in only):
        os.write(master, b"yes abc\n"); time.sleep(1); os.write(master, b"\x03"); got = until(b"]# ", 10)
        check("yes + Ctrl+C", got.count(b"abc") > 5 and got.endswith(b"]# "), repr(got[-60:]))
    if "hostname" in have and (not only or "hostname" in only):
        a = run("hostname"); run("hostname z80a"); b = run("hostname"); run("rm /etc/hostname"); check("hostname", (a, b) == ("tizix", "z80a"), a + b)
    # NET: python/cpmsim.py is the modem of cpmsim; for the other machines see test_esp_net.py
    if tzpaths.ARCH == "z80-z80pack" and "dig" in have and (not only or "dig" in only):
        srv = socket.socket(); srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); srv.bind(("127.0.0.1", 0)); srv.listen(4)
        threading.Thread(target=dns_server, args=(srv,), daemon=True).start()
        s = "127.0.0.1:%d" % srv.getsockname()[1]
        run("net &")
        got = run("dig @%s a.test" % s); check("dig A", got.count("a.test.\t300\tIN\tA\t10.1.2.") == 2, got)
        got = run("dig @%s a.test +short" % s); check("dig +short", got == "10.1.2.3\n10.1.2.4", got)
        got = run("dig @%s a.test TXT +short" % s); check("dig TXT, 200 characters", got == '"' + "0123456789" * 20 + '"', got)
        got = run("dig @%s nosuch.test" % s); check("dig NXDOMAIN", "NXDOMAIN" in got, got)
        got = run("host a.test " + s); check("host", got == "a.test. has address 10.1.2.3\na.test. has address 10.1.2.4", got)
        got = run("host -t MX a.test " + s); check("host -t MX", got == "a.test. mail is handled by 10 mail.a.test.", got)
        got = run("host 1.2.3.4 " + s); check("host PTR", got == "4.3.2.1.in-addr.arpa. domain name pointer foo.test.", got)
        got = run("nslookup a.test " + s); check("nslookup", "Server:  " + s in got and "Address: 10.1.2.4" in got, got)
        bad = socket.socket(); bad.bind(("127.0.0.1", 0)); p = bad.getsockname()[1]; bad.close()      # a port nobody listens on
        got = run("dig @127.0.0.1:%d a.test" % p); check("dig, connection refused", "no connection" in got, got)
        got = run("dig @%s a.test +short" % s); check("dig after that", got == "10.1.2.3\n10.1.2.4", got)
        got = run("netstat"); check("netstat", got.startswith("Proto"), got)
        got = run("ifconfig"); check("ifconfig", "state: idle" in got, got)
finally:
    proc.terminate(); proc.wait()
# two processes in the file system at once must not damage the disk
img = DSK.split("@@")
if len(img) > 1:
    open("fat.img", "wb").write(open(img[0], "rb").read()[int(img[1]):])
r = subprocess.run(["fsck.fat", "-n", "fat.img" if len(img) > 1 else DSK], capture_output=True, text=True) if shutil.which("fsck.fat") else None
if r: check("the FAT is in order", r.returncode == 0, (r.stdout + r.stderr))
print("=== %s === (%d checks)" % ("ALL PASS" if not fails else "%d FAIL" % fails, done))
sys.exit(1 if fails or done < 2 else 0)      # the disk check alone is no test
