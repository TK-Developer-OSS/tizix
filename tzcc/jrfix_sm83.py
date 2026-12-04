#!/usr/bin/env python3
# jrfix_sm83.py - tzcc --tizix-user-sm83 の後段。範囲外になった jr だけを遠いジャンプにする。
#
#   tizix_sm83.c はセグメント内 jp を jr に落とす(jr は相対分岐 = 基準番地に依存しない)。
#   変換で挿入した分だけ ±127 を超えた jr が出る。sdasgb は "Branching Range Exceeded" を報告して
#   .rel を消す(黙って壊れない)ので、報告された jr だけを
#       call ___fjmp / .dw <label>        (___fjmp = 0x01EA、カーネルの ROM。BC を足して飛ぶ。全レジスタとフラグを保つ)
#   に置き換えて再アセンブルする(置換で伸びるので収束まで反復)。条件付きは条件を反転した jr で飛び越す。
#
#   使い方: python3 jrfix_sm83.py <in.s> <out.rel> [--as sdasgb] [--max-iter N]
import io
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import peep

JR_COND = re.compile(r'^(\s*)jr\s+(nz|z|nc|c)\s*,\s*(.+?)\s*$', re.I)
JR_UNCOND = re.compile(r'^(\s*)jr\s+([^,]+?)\s*$', re.I)
INV_JR = {'nz': 'z', 'z': 'nz', 'nc': 'c', 'c': 'nc'}
RANGE_ERR = re.compile(r':(\d+): Error: <a> Branching Range Exceeded')


XIP = False


def far(ind, target):
    if XIP:
        return [f"{ind}jp {target}"]     # code at a fixed ROM address: an absolute jump is all it takes
    return [f"{ind}call ___fjmp", f"{ind}.dw {target}"]


def main():
    global XIP
    argv = sys.argv[1:]
    asm = rel = None
    assembler = "sdasgb"
    tzcc = os.path.join(os.path.dirname(os.path.abspath(__file__)), "tzcc")
    max_iter = 20
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == '--as':
            assembler = argv[i + 1]; i += 2
        elif a == '--xip':
            XIP = True; i += 1
        elif a == '--tzcc':
            tzcc = argv[i + 1]; i += 2
        elif a == '--max-iter':
            max_iter = int(argv[i + 1]); i += 2
        elif asm is None:
            asm = a; i += 1
        elif rel is None:
            rel = a; i += 1
        else:
            sys.exit(f"jrfix_sm83.py: unexpected argument: {a}")
    if not asm or not rel:
        sys.exit("usage: jrfix_sm83.py <in.s> <out.rel> [--as sdasgb] [--max-iter N]")

    # 1) 覗き穴最適化(tzcc の jr の形に対して) 2) SM83 の命令へ展開 3) 範囲外の jr を直す
    peep.run(asm)
    r = subprocess.run([tzcc, "--sm83-expand", asm] + (["--xip"] if XIP else []))
    if r.returncode != 0:
        sys.exit("jrfix_sm83.py: --sm83-expand failed on " + asm)

    text = io.open(asm, encoding="utf-8").read()
    if '___fjmp' not in text and not XIP:
        text += "\n    .globl ___fjmp\n"
        io.open(asm, "w", encoding="utf-8", newline='\n').write(text)

    fixed_total = 0
    seq_id = 900000
    for it in range(1, max_iter + 1):
        r = subprocess.run([assembler, "-g", "-o", rel, asm], capture_output=True, text=True)
        out = (r.stdout or "") + (r.stderr or "")
        bad = sorted({int(m.group(1)) for m in RANGE_ERR.finditer(out)}, reverse=True)
        if not bad:
            if r.returncode != 0 or not os.path.exists(rel):
                sys.stderr.write(out)
                sys.exit(r.returncode or 1)
            if fixed_total:
                print(f"jrfix_sm83.py: {fixed_total} out-of-range jr made far -> {rel}")
            return 0
        lines = io.open(asm, encoding="utf-8").read().split('\n')
        for ln in bad:
            cur = lines[ln - 1]
            m = JR_COND.match(cur)
            if m:
                ind, cc, target = m.group(1), m.group(2).lower(), m.group(3).strip()
                seq_id += 1
                skp = f"L_fixjr_{seq_id}"
                if XIP:
                    lines[ln - 1] = f"{ind}jp {cc}, {target}"
                    fixed_total += 1
                    continue
                lines[ln - 1:ln] = [f"{ind}jr {INV_JR[cc]}, {skp}"] + far(ind, target) + [f"{skp}:"]
                fixed_total += 1
                continue
            m = JR_UNCOND.match(cur)
            if m:
                lines[ln - 1:ln] = far(m.group(1), m.group(2).strip())
                fixed_total += 1
                continue
            sys.exit(f"jrfix_sm83.py: {asm}:{ln} is not a jr: {cur.strip()}")
        io.open(asm, "w", encoding="utf-8", newline='\n').write('\n'.join(lines))
    sys.exit(f"jrfix_sm83.py: did not converge in {max_iter} iterations ({asm})")


if __name__ == '__main__':
    sys.exit(main())
