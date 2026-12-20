#!/usr/bin/env python3
"""mkroms.py OUTDIR : our own stand-in ROMs for MAME's pcw8256 (no Amstrad code; never published with Amstrad's).
  40026.ic701  the printer controller (8041), 1KB: an idle loop, and at 0x300 our Z80 boot program (stage1.s), which
               MAME (0.264, pcw.cpp machine_reset) copies to RAM 0x0002 at reset instead of running the 8041's hand-over.
  40027.ic801  the keyboard controller (8048), 1KB: scans the 11 key lines (P1 low 8, P2 b7-4 high 4, read on BUS) and
               sends each, inverted (1 = pressed), to the gate array as 12 bits (4 bits of line, 8 of data, MSB first) on
               P2 b0 (data) clocked by P2 b1 falling, as pcw.cpp's mcu_transmit_serial reads them; the gate array keeps
               them at 0x3FF0 + line of bank 3.  Six data changes with the clock high start a new frame.
MAME warns that the checksums are wrong; that is expected."""
import os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from ihx2inc import read_ihx


def stage1():
    with tempfile.TemporaryDirectory() as t:
        subprocess.check_call(["sdasz80", "-o", t + "/s.rel", os.path.join(HERE, "stage1.s")])
        subprocess.check_call(["sdldz80", "-n", "-i", t + "/s.ihx", t + "/s.rel"], stdout=subprocess.DEVNULL)
        m = read_ihx(t + "/s.ihx")
    if min(m) < 2 or max(m) > 0x101: sys.exit("stage1 outside 0x0002-0x0101")
    b = bytearray(256)
    for a, v in m.items(): b[a - 2] = v
    return bytes(b)


def printer():
    rom = bytearray(0x400)
    rom[0x000:0x002] = b"\x04\x40"        # JMP 0x040 (MAME writes 0x40 at byte 1 anyway)
    rom[0x040:0x042] = b"\x04\x40"        # JMP 0x040: idle
    rom[0x300:0x400] = stage1()
    return bytes(rom)


def keyboard():
    # a tiny two-pass MCS-48 assembler for the few instructions used; everything is in page 0
    P = []
    def op(*b): P.append(list(b))
    def lab(n): P.append(n)
    lab("start"); op(0xBA, 0)                                    # MOV R2,#0      line
    lab("loop")
    for v in (0xF3, 0xF2) * 3: op(0x23, v); op(0x3A)             # MOV A,#v / OUTL P2,A: sync, clock high
    op(0xFA); op(0x03, "t1"); op(0xA3); op(0x39)                 # MOV A,R2 / ADD A,#t1 / MOVP A,@A / OUTL P1,A
    op(0xFA); op(0x03, "t2"); op(0xA3); op(0x3A)                 # ... OUTL P2,A
    op(0x08); op(0x37); op(0xAB)                                 # INS A,BUS / CPL A / MOV R3,A
    op(0xFA); op(0x47); op(0xBC, 4); op(0x14, "send")            # MOV A,R2 / SWAP A / MOV R4,#4 / CALL send
    op(0xFB); op(0xBC, 8); op(0x14, "send")                      # MOV A,R3 / MOV R4,#8 / CALL send
    op(0x1A); op(0xFA); op(0xD3, 11); op(0x96, "loop")           # INC R2 / MOV A,R2 / XRL A,#11 / JNZ loop
    op(0x04, "start")                                            # JMP start
    lab("send"); op(0xF7); op(0xAD)                              # RLC A / MOV R5,A
    op(0x23, 0xF2); op(0xE6, "s0"); op(0x43, 0x01)               # MOV A,#F2 / JNC s0 / ORL A,#1
    lab("s0"); op(0x3A); op(0x53, 0xFD); op(0x3A)                # OUTL P2,A (clock high) / ANL A,#FD / OUTL P2,A (falls)
    op(0xFD); op(0xEC, "send"); op(0x83)                         # MOV A,R5 / DJNZ R4,send / RET
    lab("t1"); op(*[0xFF ^ (1 << i) for i in range(8)], 0xFF, 0xFF, 0xFF)
    lab("t2"); op(*([0xF3] * 8), 0xE3, 0xD3, 0xB3)
    labels, pc = {}, 0
    for x in P:
        if isinstance(x, str): labels[x] = pc
        else: pc += len(x)
    rom = bytearray(0x400)
    pc = 0
    for x in P:
        if isinstance(x, str): continue
        for b in x:
            rom[pc] = labels[b] if isinstance(b, str) else b
            pc += 1
    if pc > 0x100: sys.exit("keyboard program over page 0")
    return bytes(rom)


out = sys.argv[1] if len(sys.argv) > 1 else os.path.expanduser("~/mame/roms/pcw8256")
os.makedirs(out, exist_ok=True)
for name, data in (("40026.ic701", printer()), ("40027.ic801", keyboard())):
    with open(os.path.join(out, name), "wb") as f: f.write(data)
    print("mkroms: %s/%s (%d bytes)" % (out, name, len(data)))
