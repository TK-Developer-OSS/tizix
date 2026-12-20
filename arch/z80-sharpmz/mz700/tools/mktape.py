#!/usr/bin/env python3
"""mktape.py MZF FATIMG OUT.WAV : the MZ-700 tape, as a 44.1kHz 8-bit WAV.
  1. MZF (the kernel, mkmzf.py) in the standard MZ format: long gap, long tape mark, header, checksum, the header
     again, short gap, short tape mark, data, checksum.  (The data is recorded once, not twice as usual: the real
     monitor only reads the copy after a checksum error.)
  2. The FAT volume in tizix's fast block format (see diskio.c): only the sectors in use, in the order a lookup needs
     them: the boot sector, the FAT, the root directory, the other directories, then the files' sectors.
     Then an end-of-tape block (sector 0xFFFF).
  Prints the time (seconds) where part 2 starts: rewind to there.  Also writes it to OUT.WAV with .tfs for the tests."""
import struct, sys, wave

RATE = 44100
HI, LO, MID = 0xD0, 0x30, 0x80
mzf_path, fat_path, out = sys.argv[1:4]
buf = bytearray()

# ---- part 1: the MZ format ----
def pulse(long):
    buf.extend(bytes([HI]) * (20 if long else 11) + bytes([LO]) * (22 if long else 12))

pulses = []                                 # for the self-check below
def p(bit): pulses.append(bit); pulse(bit)
def byte(v):
    p(1)
    for i in range(7, -1, -1): p((v >> i) & 1)
def ones(data): return sum(bin(b).count("1") for b in data) & 0xFFFF

mzf = open(mzf_path, "rb").read()
hdr, data = mzf[:128], mzf[128:]
for _ in range(22000): p(0)
for _ in range(40): p(1)
for _ in range(40): p(0)
p(1)
for b in hdr: byte(b)
for b in struct.pack(">H", ones(hdr)): byte(b)
p(1)
for _ in range(256): p(0)
for b in hdr: byte(b)
for b in struct.pack(">H", ones(hdr)): byte(b)
p(1)
buf.extend(bytes([MID]) * (RATE // 2))
for _ in range(11000): p(0)
for _ in range(20): p(1)
for _ in range(20): p(0)
p(1)
body_at = len(pulses)
for b in data: byte(b)
for b in struct.pack(">H", ones(data)): byte(b)
p(1)
for _ in range(256): p(0)

# the stand-in monitor's tape-mark finder (tools/monitor.s) must stop right before the header and the data
def marks(ps):
    found, longs, shorts, i = [], 0, 0, 0
    state = "L"
    for i, b in enumerate(ps):
        if state == "L":
            if b: longs += 1
            elif longs >= 16: state, shorts = "S", 1
            else: longs = 0
        else:
            if not b: shorts += 1
            elif shorts >= 16: found.append(i + 1); state, longs = "L", 0
            else: state, longs = "L", 1
    return found
m = marks(pulses)
hdr_at = 22000 + 81
assert m[:2] == [hdr_at, body_at], ("tape marks", m[:3], hdr_at, body_at)
buf.extend(bytes([MID]) * RATE)
t_fs = len(buf) / RATE

# ---- part 2: the volume in fast blocks ----
level = [HI]
def hw(long):
    level[0] = LO if level[0] == HI else HI
    buf.extend(bytes([level[0]]) * (8 if long else 4))
def fbyte(v):
    for i in range(7, -1, -1): hw((v >> i) & 1)
    hw(1)                                   # stop
def block(sec, payload):
    for _ in range(600): hw(0)
    fbyte(0xA5)
    body = struct.pack("<H", sec) + payload
    for b in body: fbyte(b)
    for b in struct.pack("<H", sum(body) & 0xFFFF): fbyte(b)

img = open(fat_path, "rb").read()
bps, spc, rsv, nfat, nroot = struct.unpack_from("<HBHBH", img, 11)
fatsz = struct.unpack_from("<H", img, 22)[0]
assert bps == 512 and spc == 1 and rsv == 1 and nfat == 1 and fatsz == 1, "diskio.c expects FAT at sector 1, 1 sector"
root0 = rsv + nfat * fatsz
data0 = root0 + (nroot * 32 + 511) // 512
fat = img[512:1024]
def nxt(c):
    v = struct.unpack_from("<H", fat, c * 3 // 2)[0]
    return (v >> 4) if c & 1 else (v & 0xFFF)
def chain(c):
    out = []
    while 2 <= c < 0xFF0:
        out.append(c); c = nxt(c)
    return out
def sec(c): return data0 + (c - 2) * spc
dirs, files = [], []
def walk(secs):
    for s in secs:
        for e in range(16):
            ent = img[s * 512 + e * 32:s * 512 + e * 32 + 32]
            if ent[0] == 0: return
            if ent[0] == 0xE5 or ent[11] == 0x0F or ent[0] == ord("."): continue
            cl = struct.unpack_from("<H", ent, 26)[0]
            if ent[11] & 0x10:
                ss = [sec(c) for c in chain(cl)]
                dirs.extend(ss); walk(ss)
            elif ent[11] & 0x08 == 0:
                files.extend(sec(c) for c in chain(cl))
walk(range(root0, data0))
order = list(range(data0)) + sorted(dirs) + sorted(files)
assert len(set(order)) == len(order)
for _ in range(2000): hw(0)
for s in order: block(s, img[s * 512:s * 512 + 512])
block(0xFFFF, bytes(512))
for _ in range(600): hw(0)
buf.extend(bytes([MID]) * RATE)

w = wave.open(out, "wb")
w.setnchannels(1); w.setsampwidth(1); w.setframerate(RATE)
w.writeframes(bytes(buf))
w.close()
open(out[:-4] + ".tfs", "w").write("%.3f\n" % t_fs)
print("mktape: MZF %d bytes, volume %d sectors on the tape (%d dirs, %d files), %.1f s, volume part at %.3f s -> %s"
      % (len(mzf), len(order), len(dirs), len(files), len(buf) / RATE, t_fs, out))
