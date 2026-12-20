#!/usr/bin/env python3
"""mkmzf.py BOOT.IHX KERNEL.BIN OUT.MZF : the MZ-700 tape image.
  MZF = a 128B header (type 1 = machine code, 17B name ended by 0x0D, size, load address, exec address)
  followed by the data.  The data is boot.s (padded to STUB = 0x60 bytes) and then the kernel image."""
import struct, sys
from ihx2inc import read_ihx

STUB = 0x60
boot_ihx, kernel_bin, out = sys.argv[1:4]
mem = read_ihx(boot_ihx)
end = max(mem) + 1
if end - 0x1200 > STUB: sys.exit("boot stub is %d bytes, over %d" % (end - 0x1200, STUB))
stub = bytes(mem.get(a, 0) for a in range(0x1200, 0x1200 + STUB))
kernel = open(kernel_bin, "rb").read()
data = stub + kernel
if 0x1200 + len(data) > 0xCF00: sys.exit("image runs into the copier at 0xCF00")
name = b"TIZIX".ljust(16, b"\x0d") + b"\x0d"
hdr = bytes([1]) + name + struct.pack("<HHH", len(data), 0x1200, 0x1200)
hdr = hdr.ljust(128, b"\x00")
open(out, "wb").write(hdr + data)
print("mkmzf: %d bytes (stub %d + kernel %d) -> %s" % (len(data), STUB, len(kernel), out))
