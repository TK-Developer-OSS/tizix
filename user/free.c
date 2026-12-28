/* user/free.c - 外部コマンド free(#64)
 *
 *   free : プロセス枠の使用状況を表示する。全アーキ共通のファイルだが、枠の
 *   数え方がカーネルの作りで違うので、中身は 2 本に分かれている(下の #ifdef)。
 *
 *   z80(4KB ブロック、固定番地の pid 表を直接読む):
 *     blocks 2-7: 6 x 4KB = 24KB
 *     used 3 (12KB)  free 3 (12KB)  largest free run 3 (12KB)
 *     2:# 3:# 4:# 5:. 6:. 7:.
 *
 *   syscall で入るアーキ(stdio.h が TZ_SYSCALL を定義。m68k-mega / esp32-wroom-32e。
 *   スロット 1..N-1、状態は syscall 20 で聞く):
 *     slots 1-30: 30 x 32KB = 960KB
 *     used 2 (64KB)  free 28 (896KB)  largest free run 28 (896KB)
 *     1:# 2:# 3:. …
 *
 *   「largest free run」= 連続した空きの最大。kexec は連続した空きにしか
 *   載せないので、**`sh: X: no free block` が出るかどうかはこの数で決まる**
 *   (合計の空きが足りていても分断されていれば載らない)。
 *   マップの記号: . = 空き / # = プロセス(先頭・継続とも)/ p = パイプの
 *   バッファ / x = 使えない(起動時メモリチェックで不良)。
 *
 *   値の意味は src/kmem.h(PID_FREE=0 / PID_CONT=0xFD / PID_PIPEBUF=0xFC /
 *   PID_BAD=0xFB)と一致させること。
 */
#include "stdio.h"

#ifdef TZ_SYSCALL
/* ------------------------------------------------------------------
 * syscall 版。1 スロットの大きさ(KB)は arch の include/plat.h が
 * PROC_SLOT_KB で出す(コードとデータで枠が分かれるアーキは合計)。
 * ------------------------------------------------------------------ */
#ifndef PROC_SLOT_KB
#error "PROC_SLOT_KB が未定義(arch/<arch>/include/plat.h で 1 スロットの KB 数を定義する)"
#endif
#define PID_PIPEBUF  0xFC

static unsigned long slot_pid(unsigned n)
{
        return syscall5(20, (unsigned long)n, 0, 0, 0);
}

static void kb(unsigned n)
{
        prs(" (");
        prnum(n * PROC_SLOT_KB);
        prs("KB)");
}

int main(int argc, char **argv)
{
        unsigned n, nslot = 0, used = 0, fre = 0, run = 0, best = 0;
        unsigned long p;

        (void)argc;
        (void)argv;
        for (n = 1; ; n++) {
                p = slot_pid(n);
                if (p == 0xFFFFFFFFUL)
                        break;
                nslot++;
                if (p == 0) {
                        fre++;
                        run++;
                        if (run > best) best = run;
                } else {
                        used++;
                        run = 0;
                }
        }

#if defined(__ia16__)
        /* x86: プロセススロットはメモリの大きさと無関係の表(1KB 数は出さない)。メモリはブロック行を見る */
        prs("process slots 1-");
        prnum(nslot);
        prs(": used ");
        prnum(used);
        prs(", free ");
        prnum(fre);
        putchar('\n');
#else
        prs("slots 1-");
        prnum(nslot);
        prs(": ");
        prnum(nslot);
        prs(" x ");
        prnum(PROC_SLOT_KB);
        prs("KB = ");
        prnum(nslot * PROC_SLOT_KB);
        prs("KB\n");
        prs("used ");
        prnum(used);
        kb(used);
        prs("  free ");
        prnum(fre);
        kb(fre);
        prs("  largest free run ");
        prnum(best);
        kb(best);
        putchar('\n');

#endif

        for (n = 1; n <= nslot; n++) {
                p = slot_pid(n);
                prnum(n);
                putchar(':');
                if (p == 0) putchar('.');
                else if (p == PID_PIPEBUF) putchar('p');
                else putchar('#');
                putchar(n % 10 == 0 ? '\n' : ' ');
        }
        if (nslot % 10) putchar('\n');
#if defined(__ia16__)
        /* x86-ia16: stage2 が BIOS から集めたメモリ情報(syscall 53)。従来メモリは 64KB 単位でスロットになる。
         * 拡張メモリ(1MB 超)は今はまだ使っていない。 */
        prs("blocks (4KB): total ");
        prnuml(syscall5(53, 6, 0, 0, 0));
        prs(", used ");
        prnuml(syscall5(53, 7, 0, 0, 0));
        prs(", free ");
        prnuml(syscall5(53, 8, 0, 0, 0));
        prs(", largest free run ");
        prnuml(syscall5(53, 9, 0, 0, 0));
        putchar('\n');
        prs("memory: conventional ");
        prnuml(syscall5(53, 0, 0, 0, 0));
        prs("KB, extended ");
        {
                /* INT 15h/88h は 64MB 弱で頭打ち(AX=0xFFFF)。syscall の 0xFFFF は -1 に化けるので頭打ちと見て注記する。
                 * 実際の量は E801(1〜16MB の KB + 16MB 超の 64KB 単位)から 32bit で合成する。 */
                unsigned long a88 = syscall5(53, 1, 0, 0, 0);
                unsigned long lo = syscall5(53, 2, 0, 0, 0);
                unsigned long hi = syscall5(53, 3, 0, 0, 0);
                if (lo == 0xFFFFFFFFUL) lo = 0xFFFF;
                if (hi == 0xFFFFFFFFUL) hi = 0xFFFF;
                if (hi != 0 || lo != 0) {
                        prnuml(lo + (hi << 6));
                        prs("KB");
                } else if (a88 == 0xFFFFFFFFUL) {
                        prs("65535KB+");
                } else {
                        prnuml(a88);
                        prs("KB");
                }
        }
        putchar('\n');
        prs("  E801: ");
        prnuml(syscall5(53, 2, 0, 0, 0));
        prs("KB + ");
        prnuml(syscall5(53, 3, 0, 0, 0));
        prs(" x 64KB\n");
        prs("slots ");
        prnuml(syscall5(53, 4, 0, 0, 0));
        {
                /* アンリアルモードを持つ arch だけが selector 5 に答える(持たない arch は 0xFFFF=-1 → 表示しない) */
                unsigned long um = syscall5(53, 5, 0, 0, 0);
                if (um != 0xFFFFFFFFUL) {
                        prs(", unreal mode ");
                        prs(um == 1 ? "ok" : "no");
                }
        }
        putchar('\n');
        prs("syscall stack headroom ");
        prnuml(syscall5(53, 10, 0, 0, 0));
        prs("B, kernel stack headroom ");
        prnuml(syscall5(53, 11, 0, 0, 0));
        prs("B\n");
#endif
        return 0;
}

#else
/* ------------------------------------------------------------------
 * z80 版。pid 表(KW_PIDTAB = 0x8400、block 0..7 の 8B)を peek で読む。
 * user/sh.c も同じ表を直接読んでいる(前景待ちの判定)。**読むだけ**。
 *
 * 掟(tzcc): printf 不使用 / 乗除算を書かない(×4 は加算)/
 *           関数間で同名ローカル禁止。
 * ------------------------------------------------------------------ */

#if defined(ARCH_Z80_GB)
/* Game Boy: blocks 1..4 are the 4 banks (8KB) of the cartridge SRAM; the table moved up by 0x5000 (src/kmem.h) */
#define KW_PIDTAB    0xD400
#define BLK_LO       1
#define BLK_HI       5
#define BLK_TITLE    "blocks 1-4: 4 x 8KB = 32KB\n"
#else
#define KW_PIDTAB    0x8400
#define BLK_LO       2
#define BLK_HI       8
#define BLK_TITLE    "blocks 2-7: 6 x 4KB = 24KB\n"
#endif
#define PID_PIPEBUF  0xFC
#define PID_BAD      0xFB

static void kb(unsigned char kb_n)
{
    unsigned kb_v;

    kb_v = kb_n + kb_n;
    kb_v = kb_v + kb_v;               /* ×4 = KB */
#if defined(ARCH_Z80_GB)
    kb_v = kb_v + kb_v;               /* ×8 (Game Boy) */
#endif
    prs(" (");
    prnum(kb_v);
    prs("KB)");
}

int main(int argc, char **argv)
{
    unsigned char fr_b;
    unsigned char fr_p;
    unsigned char fr_used;
    unsigned char fr_free;
    unsigned char fr_run;
    unsigned char fr_best;

    (void)argc;
    (void)argv;
    fr_used = 0;
    fr_free = 0;
    fr_run = 0;
    fr_best = 0;
    for (fr_b = BLK_LO; fr_b < BLK_HI; fr_b++) {
        fr_p = peek(KW_PIDTAB + fr_b);
        if (fr_p == 0) {
            fr_free++;
            fr_run++;
            if (fr_run > fr_best) fr_best = fr_run;
        } else {
            fr_used++;
            fr_run = 0;
        }
    }

    prs(BLK_TITLE);
    prs("used ");
    prnum(fr_used);
    kb(fr_used);
    prs("  free ");
    prnum(fr_free);
    kb(fr_free);
    prs("  largest free run ");
    prnum(fr_best);
    kb(fr_best);
    putchar('\n');

    for (fr_b = BLK_LO; fr_b < BLK_HI; fr_b++) {
        fr_p = peek(KW_PIDTAB + fr_b);
        putchar('0' + fr_b);
        putchar(':');
        if (fr_p == 0) putchar('.');
        else if (fr_p == PID_PIPEBUF) putchar('p');
        else if (fr_p == PID_BAD) putchar('x');
        else putchar('#');
        putchar(' ');
    }
    putchar('\n');
    return 0;
}

#endif
