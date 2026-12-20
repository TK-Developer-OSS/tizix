#!/usr/bin/env python3
"""mktape.py KERNEL.BIN FATIMG OUT.P6 : the PC-6001 tape, as the bytes the sub CPU hands to the main CPU (the form
MAME's pc6001 cart2 slot takes; on a real tape they would be recorded at 1200 baud).
  A block = 'T' 'Z' 0xA5, the sector (2 bytes, low first), 512 bytes, the 16-bit sum of the sector and data bytes.
  1. The kernel: blocks 0x8000 + n (n = 0, 1, ...; the last one also has bit 14), for tools/p6rom.s.
  2. The FAT volume: only the sectors in use, in the order a lookup needs them: the boot sector, the FAT, the root
     directory, the other directories, then the files' sectors (as arch/z80-sharpmz/mz700/tools/mktape.py).
  3. An end block (sector 0xFFFF)."""
import struct, sys

kernel_path, fat_path, out = sys.argv[1:4]
buf = bytearray()
def block(sec, payload):
    body = struct.pack("<H", sec) + payload
    buf.extend(b"TZ\xa5" + body + struct.pack("<H", sum(body) & 0xFFFF))

kernel = open(kernel_path, "rb").read().rstrip(b"\0")   # the zeros after the image end are not needed
kernel += bytes(-len(kernel) % 512)
nk = len(kernel) // 512
for n in range(nk):
    block(0x8000 + n + (0x4000 if n == nk - 1 else 0), kernel[n * 512:n * 512 + 512])
t_fs = len(buf)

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
for s in order: block(s, img[s * 512:s * 512 + 512])
block(0xFFFF, bytes(512))
open(out, "wb").write(bytes(buf))
print("mktape: kernel %d blocks, volume %d sectors (%d dirs, %d files), %d bytes = %.0f s at 100 B/s (volume part %.0f s)"
      % (nk, len(order), len(dirs), len(files), len(buf), len(buf) / 100, (len(buf) - t_fs) / 100))
