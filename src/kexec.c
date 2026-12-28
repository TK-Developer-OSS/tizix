/* kexec.c - 外部コマンドの fork/ロード (tizix scheduler 版)
 *
 *   検証済み資産(ktest.s / sched_kexit.s)をC に写したもの:
 *     - 再配置は hello の 1 箇所のみ: offset 0x29 の call _main に base 加算。
 *       _printf(0x0003)/_kexit(0x0006) は絶対=カーネル入口、触らない。
 *       データ参照は iy 実行時加算(iy_reg.py) なので触らない。
 *     - 偽コンテキスト seed: ブロック頂上-14B に 7 ワードを積み、restore が
 *       pop iy/ix/hl/de/bc/af → ei → reti でエントリ(base+0x20)へ入る。
 *       crt0cmd の _start が最初に SP=頂上へ張り直すので seed 領域は再利用。
 *
 *   注: ROM 埋め込みイメージ用の kexec(img,len) は cmdimg 廃止に伴い削除。
 *       コマンドは全て FAT 上にあり kexec_file() のみを使う。
 *
 *   PCB は crt0.s / kmem.h と一致(0=free):
 *     pid_tbl[block] @ 0x8400 (1B)   sp_tbl[block] @ 0x8408 (2B)  block 0..7
 */

#include "ff.h"
#include "kexec.h"
#include "kmem.h"
#include "io.h"        /* krun_wait: con_break / kputchar (#35) */
#include "pipe.h"      /* krun_wait: kill_proc */

/* ps 用にコマンド名/引数を中央表(KW_CMDNAME/KW_CMDARGS)へ書く。
 *   本家 Unix の p_comm と同じ発想でプロセス自身ではなくカーネル側に持つ ──
 *   ps はスロット番号 n でここを直に覗くだけ。表の置き場所はアーキごとに
 *   kmem.h が決める(z80 は block0 の gap1、m68k-mega は kwork)。書き方は
 *   1 本(#78 で z80 専用だった処理を括り出した)。
 *   cmdname: fname の basename(拡張子除く)。15 文字超は切り詰め。
 *   args   : argpack の先頭 argc トークンをスペース区切りで詰める。
 *            7 文字超は切り詰め。どちらも NUL 終端。
 *   x86-ia16 は kwork に表を持っていないので対象外(#77 で当面リリース外)。
 *   #54: z80-tkboard の SD_DEBUG ビルドは ps 自体を落としている(builtin.c
 *   参照、プローブ用 ROM 容量確保のため)ので、使われないこの書き込みも
 *   一緒に外して容量を空ける。 */
#if !defined(ARCH_X86_IA16) && !defined(SD_DEBUG)
static void ps_note(unsigned char n, const char *fname,
                    const char *argpack, unsigned char argc)
{
    {
        unsigned char *cndst = (unsigned char *)KW_CMDNAME + (unsigned)n * KW_CMDNAME_LEN;
        const char *cp, *cbase;
        unsigned char ci = 0;

        cbase = fname;
        for (cp = fname; *cp; cp++)
            if (*cp == '/') cbase = cp + 1;
        while (cbase[ci] && cbase[ci] != '.' && ci < KW_CMDNAME_LEN - 1) {
            cndst[ci] = cbase[ci];
            ci++;
        }
        cndst[ci] = 0;
    }
    {
        unsigned char *ardst = (unsigned char *)KW_CMDARGS + (unsigned)n * KW_CMDARGS_LEN;
        unsigned char ai = 0, seen = 0, adi = 0;
        char c;

        /* argc>0 の呼び出しは常に argpack 非NULL(全呼び出し元で保証、
         * kexec.h の呼び出し規約通り)なので NULL チェックは不要。 */
        while (seen < argc && ai < KW_CMDARGS_LEN - 1) {
            c = argpack[adi++];
            if (c == 0) {
                seen++;
                if (seen >= argc) break;
                c = ' ';
            }
            ardst[ai++] = c;
        }
        ardst[ai] = 0;
    }
}
#endif

#if defined(ARCH_X86_IA16)
/* ---- x86-ia16: segment = process base (same role as a Z80 block) ----
 *   Conventional memory outside the kernel (segment 0x1000, 64KB) is a pool of 4KB blocks; a process takes the number of
 *   contiguous blocks it needs (from the .BIN header's __bss_end + 2KB of stack). The block count follows the amount of
 *   conventional memory measured at boot (#186).
 *   Pool order:
 *     - low blocks, segments 0x0100 .. 0x0F00 (physical 0x1000..0xFFFF): the area stage1 (0x7C00) and stage2 (0x8000) used
 *       to load the kernel. They are dead once the kernel runs; the IVT / BDA / boot info sit below 0x1000.
 *       (Left unused, this is 60KB: the difference between a 128KB machine that boots the shell and one that cannot.)
 *     - the kernel window (segments 0x1000..0x1F00) is skipped,
 *     - blocks from segment 0x2000 up to the end of conventional memory.
 *   A run of blocks must be contiguous, so an allocation never spans the gap after the last low block.
 *   See arch/x86-ia16/BOOTMAP.md for the boot jumps and the physical memory map.
 *   The process table (slots) stays at X86_MAXSLOT entries (slot0 = kernel/shell). A block belongs to the slot whose
 *   [x86_slot_seg[slot], +x86_slot_blk[slot]) holds it while pid[slot] != 0, so nothing is freed explicitly on exit.
 *   The .BIN is loaded at pseg:0x0100 (.COM style), arguments at pseg:0x0080, the stack at the end of the allocation.
 *   Fake context (matches the pop sequence of _isr08 in crt0.s):
 *     [es][ds][bp][di][si][dx][cx][bx][ax][IP][CS][FLAGS]  = 12 words
 *   First entry: all GPRs 0, DS=ES=CS=pseg, IP=0x0100, FLAGS=0x0202 (IF=1).
 */
extern void farcpy(unsigned dseg, unsigned doff, const void *src, unsigned n);
extern unsigned x86_lowword(unsigned off);   /* arch/x86-ia16/sysfile.c: one word at 0000:off */

#define X86_NSLOT      x86_nslots()      /* slots actually used (from the memory size at boot; at most X86_MAXSLOT) */
extern unsigned x86_nslots(void);
#define X86_POOL_SEG   0x2000u
#define X86_BLK_PARA   0x100u              /* 4KB = 0x100 paragraphs */
#define X86_POOL_LOW   15u                 /* low blocks: segments 0x0100 .. 0x0F00 */
#define X86_STACK      0x800u              /* minimum stack 2KB */

unsigned x86_slot_seg[X86_MAXSLOT] = { 0x1000 };   /* read by crt0.s (cseg of the slot) */
unsigned x86_slot_blk[X86_MAXSLOT];                 /* blocks of the slot (0 = kernel slot / unused) */

/* segment of pool block p / pool block of a segment */
static unsigned pool_seg(unsigned p)
{
	return p < X86_POOL_LOW ? (p + 1) * X86_BLK_PARA : X86_POOL_SEG + (p - X86_POOL_LOW) * X86_BLK_PARA;
}
static unsigned pool_idx(unsigned seg)
{
	return seg < 0x1000u ? seg / X86_BLK_PARA - 1 : X86_POOL_LOW + (seg - X86_POOL_SEG) / X86_BLK_PARA;
}

/* Number of blocks in the pool: the low blocks plus everything from segment 0x2000 to the end of conventional memory.
 * Constant after boot. X86_MEMCAP_KB (a test knob, normally undefined) pretends the machine has less memory. */
unsigned x86_pool_blocks(void)
{
	static unsigned total;
	if (!total) {
		unsigned kb = x86_lowword(0x512);
		unsigned top, low;
		if (kb == 0)
			kb = 640u;
#ifdef X86_MEMCAP_KB
		if (kb > X86_MEMCAP_KB)
			kb = X86_MEMCAP_KB;
#endif
		top = (unsigned)(kb * 64u) & 0xFF00u;          /* end of memory as a 4KB-aligned paragraph */
		low = top >= 0x1000u ? X86_POOL_LOW : (top > X86_BLK_PARA ? top / X86_BLK_PARA - 1 : 0);
		total = low + (top > X86_POOL_SEG ? (top - X86_POOL_SEG) / X86_BLK_PARA : 0);
	}
	return total;
}

/* 1 if block b belongs to a live slot. */
static unsigned char blk_used(unsigned b)
{
	volatile unsigned char *pid = (volatile unsigned char *)KW_PIDTAB;
	unsigned k, s;
	for (k = 1; k < X86_NSLOT; k++) {
		if (pid[k] == 0 || x86_slot_blk[k] == 0)
			continue;
		s = pool_idx(x86_slot_seg[k]);
		if (b >= s && b < s + x86_slot_blk[k])
			return 1;
	}
	return 0;
}

/* Segment of the first run of `need` contiguous free blocks (first fit); 0 if there is none. */
static unsigned blk_alloc(unsigned need)
{
	unsigned total = x86_pool_blocks(), s, run = 0, b;
	for (b = 0; b < total; b++) {
		if (b == X86_POOL_LOW)
			run = 0;                    /* the kernel window lies between the low blocks and block X86_POOL_LOW */
		if (blk_used(b)) { run = 0; continue; }
		run++;
		if (run == need) {
			s = b + 1 - need;
			return pool_seg(s);
		}
	}
	return 0;
}

/* for free: sel 0 = total, 1 = used, 2 = free, 3 = largest free run */
unsigned x86_blkinfo(unsigned sel)
{
	unsigned total = x86_pool_blocks(), b, used = 0, run = 0, best = 0;
	for (b = 0; b < total; b++) {
		if (b == X86_POOL_LOW)
			run = 0;                    /* not contiguous across the kernel window */
		if (blk_used(b)) { used++; run = 0; }
		else { run++; if (run > best) best = run; }
	}
	return sel == 0 ? total : sel == 1 ? used : sel == 2 ? total - used : best;
}

unsigned char kexec_file(const char *fname, const char *arg)
{
	/* 256-byte chunks: avoids the FatFs path that reads whole sectors straight into the user buffer
	 * (INT 13h reads into any buffer other than win were unstable on x86). A chunk is always < 1 sector,
	 * so the read goes through the win cache and a memcpy. */
	static char bounce[256];
	FIL fp;
	UINT br;
	unsigned n, pseg, off, i, nblk;
	unsigned ctx[12];
	unsigned csp;
	volatile unsigned char *pid = (volatile unsigned char *)KW_PIDTAB;
	volatile unsigned      *spt = (volatile unsigned *)KW_SPTBL;
	volatile unsigned      *sst = (volatile unsigned *)KW_SSTBL;

	if (f_open(&fp, fname, FA_READ) != FR_OK)
		return 0xFF;

	for (n = 1; n < X86_NSLOT; n++)
		if (pid[n] == 0)
			break;
	if (n >= X86_NSLOT) { f_close(&fp); return 0; }

	/* Read __bss_end (bytes 2..3 of the file) from the first 256 bytes and size the allocation from it */
	if (f_read(&fp, bounce, sizeof bounce, &br) != FR_OK || br < 4) { f_close(&fp); return 0xFF; }
	{
		unsigned bssend = (unsigned char)bounce[2] | ((unsigned)(unsigned char)bounce[3] << 8);
		unsigned need;
		if (bssend < 0x104 || bssend > 0xE000) bssend = 0xF000;   /* invalid: allocate a lot, as before */
		need = (bssend + X86_STACK + 0xFFF) >> 12;
		nblk = need;
		pseg = 0;
		{	/* header word 4..5 = __xwant (arch/x86-ia16/user/crt0cmd.s): bytes wanted above the minimum (vi's text) */
			unsigned xw = (unsigned char)bounce[4] | ((unsigned)(unsigned char)bounce[5] << 8);
			if (xw && br >= 6 && xw < 0x8000u) {
				pseg = blk_alloc(need + ((xw + 0xFFFu) >> 12));
				if (pseg) nblk = need + ((xw + 0xFFFu) >> 12);
			}
		}
		if (!pseg) pseg = blk_alloc(need);
		if (!pseg) { f_close(&fp); return 0; }          /* no free block */
	}
	/* write the first chunk, then read on */
	farcpy(pseg, 0x0100, bounce, br);
	off = 0x0100 + br;
	for (;;) {
		if (f_read(&fp, bounce, sizeof bounce, &br) != FR_OK || br == 0)
			break;
		farcpy(pseg, off, bounce, br);
		off += br;
	}
	f_close(&fp);

	/* argument string -> pseg:0x0080 */
	{
		char a[64];
		i = 0;
		if (arg)
			while (arg[i] && i < 63) { a[i] = arg[i]; i++; }
		a[i] = 0;
		farcpy(pseg, 0x0080, a, i + 1);
	}

	/* fake context -> pseg:(end of the allocation - 0x10 - 24) */
	ctx[0] = pseg;      /* es */
	ctx[1] = pseg;      /* ds */
	ctx[2] = 0; ctx[3] = 0; ctx[4] = 0; ctx[5] = 0;
	ctx[6] = 0; ctx[7] = 0; ctx[8] = 0;
	ctx[9]  = 0x0100;  /* IP  = entry */
	ctx[10] = pseg;    /* CS */
	ctx[11] = 0x0202;  /* FLAGS: IF=1 */
	csp = (nblk << 12) - 0x10 - sizeof ctx;
	farcpy(pseg, csp, ctx, sizeof ctx);

	/* Order: write SP/SS first, then set the pid (if the pid came first and the PIT fired in between,
	 * _isr08 would switch to the slot with its old sp/ss and break). */
	x86_slot_seg[n] = pseg;
	x86_slot_blk[n] = nblk;
	spt[n] = csp;
	sst[n] = pseg;          /* ss_tbl[n] = process segment */
	__asm__ volatile ("" ::: "memory");
	pid[n] = (unsigned char)n;
	return (unsigned char)n;
}

/* #48: src/sh.c calls kexec_argv on every arch. The x86 user-side crt0 still splits one raw string into
 * words in argv_init.c, so the tokens are joined with spaces here and handed to kexec_file as before
 * (spaces inside quotes are not preserved; x86-ia16 is outside the release for now, #77). */
unsigned char kexec_argv(const char *fname, const char *argpack, unsigned char argc)
{
	static char joined[128];
	unsigned o = 0;
	unsigned char k;

	for (k = 0; k < argc; k++) {
		if (k && o < sizeof(joined) - 1)
			joined[o++] = ' ';
		while (*argpack) {
			if (o < sizeof(joined) - 1)
				joined[o++] = *argpack;
			argpack++;
		}
		argpack++;                            /* step over the NUL to the next token */
	}
	joined[o] = 0;
	return kexec_file(fname, joined);
}

unsigned char kload_driver(void)
{
	return 0;      /* x86 has no resident DRIVER (commands use int 0x80 directly) */
}
#elif defined(PLAT_FLAT32)
/* ---- PLAT_FLAT32(m68k-mega / esp32-wroom-32e …): スロット方式、全ポート共通 ----
 *   slot n(1..KW_NSLOT-1)が空いていれば、そこへ像を載せてプロセス表に登録する。
 *   ここにアーキに依る中身は無い。像の置き方と最初の文脈の形だけが CPU と
 *   ボードで違うので、その 2 点は arch/<arch>/loader.c の plat_load / plat_ctx に
 *   任せる(約束は src/loader.h):
 *     m68k-mega        -mpcrel の位置独立コードを 1 本そのまま読む。書き換え無し(#61)
 *     esp32-wroom-32e  コードとデータを別の枠へ置き、再配置表を当てる(#108)
 *
 *   #47 の教訓: argv[] と文字列は **像の直後の決まった場所**に置き、スタック(枠の
 *   頂上から下へ伸びる)とは離す。枠の最上端に置くとスタックがそのまま踏み潰す。
 *   偽コンテキストだけは頂上の直下に置く(すぐスタックとして再利用される一時領域)。 */
#include "loader.h"
#include "mbox.h"

unsigned char kexec_argv(const char *fname, const char *argpack, unsigned char argc)
{
    FIL fp;
    volatile unsigned char *pid = (volatile unsigned char *)KW_PIDTAB;
    unsigned long *spt = (unsigned long *)KW_SPTBL;
    struct kimage im;
    unsigned long *av;
    char *pool;
    unsigned char n, r, need, j;
    unsigned di, k, nv;

    if (f_open(&fp, fname, FA_READ) != FR_OK)
        return 0xFF;
    /* #113: 像が何スロット要るかをローダーに聞き、連続して空いているところを探す
     * (z80 の連続 N ブロックと同じ。2 個目以降は PID_CONT) */
    need = plat_need(&fp);
    if (need == 0xFF || need == 0) {
        f_close(&fp);
        return 0xFF;
    }
    for (n = 1; n + need <= KW_NSLOT; n++) {
        for (j = 0; j < need && pid[n + j] == 0; j++)
            ;
        if (j == need)
            break;
    }
    if (n + need > KW_NSLOT) {
        f_close(&fp);
        return 0;                          /* 連続した空きが無い */
    }
    r = plat_load(&fp, n, need, &im);
    f_close(&fp);
    if (r != 1)
        return r;                          /* 0 = 入らない / 0xFF = 像が変 */

    /* argv[] 配列 + トークン文字列(argpack と同じ並びのまま写す) */
    av   = (unsigned long *)im.argv;
    pool = (char *)(av + KEXEC_AV_MAX);
    nv = argc;
    if (nv > KEXEC_AV_MAX - 1) nv = KEXEC_AV_MAX - 1;
    di = 0;
    for (k = 0; k < nv; k++) {
        av[k] = (unsigned long)(pool + di);
        if (argpack)
            while (argpack[di] && di < KEXEC_POOL_MAX) { pool[di] = argpack[di]; di++; }
        pool[di++] = '\0';
    }
    av[nv] = 0;

    ps_note(n, fname, argpack, (unsigned char)nv);   /* #78: z80 と同じ ps 表示 */

    spt[n] = plat_ctx(&im, nv, (unsigned long)av);
    PROC_CLEAR_BLOCKED(n);                  /* #72 */
    mbox_slot_reset(n);                     /* #112: 前の占有者の郵便受け・依頼を持ち越さない */
    /* #82: 出力ルートを CONSOLE(0)に戻す(z80 の kexec と同じ)。前の占有者が
     * パイプの writer だった枠を再利用すると、出力がパイプへ流れてしまう。 */
    ((volatile unsigned char *)KW_OUTROUTE)[n] = 0;
    redir_inherit(*(volatile unsigned char *)KW_CURRENT, n);   /* #421: `cmd > f` の cmd にだけ効かせる */
    for (j = 1; j < need; j++)
        pid[n + j] = PID_CONT;             /* 先に続きを予約してから先頭を立てる(走り出すのは先頭) */
    pid[n] = n;
    return n;
}

/* #48: sh は引数をトークンに割って kexec_argv を呼ぶ(上)。ここは
 * 旧 2 引数入口で、arg 全体を 1 トークンとして argv に載せる(init の sh 起動)。 */
unsigned char kexec_file(const char *fname, const char *arg)
{
    return kexec_argv(fname, arg, (arg && arg[0]) ? 1 : 0);
}

unsigned char kload_driver(void)
{
    return 0;      /* 常駐 DRIVER は無い(コマンドは syscall で直接カーネルへ) */
}
#elif defined(ARCH_Z80_GB)
/* ---- Game Boy (arch/z80-gb): a block is one 8KB bank of the cartridge SRAM, at 0xA000 ----
 *   The z80 flow (src/kexec.c below) with these differences:
 *     - every block is at 0xA000; only one is mapped at a time. gb_map(n) maps block n (the scheduler keeps
 *       the mapping as part of each context, so a preemption in the middle of a load is harmless)
 *     - a process is one block (blocks are not side by side in the address space)
 *     - the stacks are in the work RAM (GB_STACK_TOP(n), arch), not in the block
 *     - the DRIVER is part of the kernel (ROM), there is nothing to load
 *   Inside the block, as on z80: header 0x00-0x1F, entry 0x20, argv[] at top-0x140, strings at top-0x100. */
#define PIDTBL   ((volatile unsigned char *)KW_PIDTAB)
#define SPTBL    ((volatile unsigned int  *)KW_SPTBL)
#define OUTROUTE ((volatile unsigned char *)KW_OUTROUTE)
#define GB_BASE  0xA000u
#define GB_TOP   0x2000u                 /* the size of a block */
#define GB_STACK_TOP(n) (0xD300u - ((unsigned)(n) - 1u) * 0x200u)   /* 512 bytes each, work RAM */

extern unsigned char gb_mapblk;           /* the block mapped now (arch crt0.s) */
extern void gb_map(unsigned char blk);

unsigned char kexec_argv(const char *fname, const char *argpack, unsigned char argc)
{
    unsigned char n, k, nv, was, pic, xip;
    UINT br;
    FIL fp;
    volatile unsigned *ctx;
    unsigned pbase, rombank;

    if (f_open(&fp, fname, FA_READ) != FR_OK)
        return 0xFF;
    if (f_size(&fp) + 0x140UL > GB_TOP) { f_close(&fp); return 0; }   /* does not fit in a block */

    for (n = PROC_BLK_LO; n < PROC_BLK_HI; n++)
        if (PIDTBL[n] == 0)
            break;
    if (n == PROC_BLK_HI) { f_close(&fp); return 0; }               /* no free block */

    /* argpack is in the caller's block (sh), which is not mapped while the new block is: copy it first */
    {
        static char apk[0xF0];
        unsigned di = 0;

        nv = argc;
        if (nv > 31) nv = 31;
        for (k = 0; k < nv; k++) {
            if (argpack)
                while (argpack[di] && di < 0xEE) { apk[di] = argpack[di]; di++; }
            apk[di++] = '\0';
        }
        argpack = apk;
    }
    was = gb_mapblk;
    gb_map(n);
    br = 0;
    f_read(&fp, (void *)GB_BASE, (UINT)f_size(&fp), &br);
    f_close(&fp);
    {
        volatile unsigned char *dst = (volatile unsigned char *)GB_BASE;
        pic = (dst[0x13] == 'P');            /* tzcc --tizix-user-sm83: position independent, BC = the base */
        xip = (dst[0x13] == 'X');            /* --sm83-xip: the code runs from ROM bank dst[0x14]; the file is a 0x20 header
                                              * and the initial data, which is addressed from BC = GB_BASE + 0x20 */
        rombank = xip ? dst[0x14] : 1;
        pbase = xip ? GB_BASE + 0x20 - 0x1000u : GB_BASE;   /* the data is linked at 0x1000 */
        pic = pic || xip;
        dst[HDR_IMGTOP]     = (unsigned char)(GB_TOP & 0xFF);
        dst[HDR_IMGTOP + 1] = (unsigned char)(GB_TOP >> 8);
        dst[HDR_NBLK]       = 1;
    }
    {
        char     *pool = (char *)(GB_BASE + GB_TOP - 0x100);
        unsigned *av   = (unsigned *)(GB_BASE + GB_TOP - 0x140);
        unsigned  di   = 0;

        for (k = 0; k < nv; k++) {
            av[k] = (unsigned)(pool + di);
            while (argpack[di] && di < 0xEE) { pool[di] = argpack[di]; di++; }
            pool[di++] = '\0';
        }
        av[nv] = 0;
    }
    gb_map(was);
    ps_note(n, fname, argpack, nv);

    /* first context, popped by the scheduler (crt0.s): the ROM banks, HB_BASE, HB_R1, block to map, hl, de, bc, af, pc */
    ctx = (volatile unsigned *)(GB_STACK_TOP(n) - 18);
    ctx[0] = (rombank << 8) | rombank;    /* l = the command's ROM bank (HB_CRB), h = the bank mapped (HB_ROM); 1 = the kernel */
    ctx[1] = pic ? pbase : 0;             /* HB_BASE: the base address the kernel calls put back into BC */
    ctx[2] = 0;                           /* HB_R1: the return address a kernel call holds (crt0.s) */
    ctx[3] = (unsigned)n << 8;            /* a = block */
    ctx[4] = nv;                          /* hl = argc */
    ctx[5] = GB_BASE + GB_TOP - 0x140;    /* de = &argv[0] */
    ctx[6] = pic ? pbase : 1;             /* bc = the base address (position independent) / number of blocks */
    ctx[7] = 0;                           /* af */
    ctx[8] = xip ? 0x4000u : GB_BASE + 0x20;   /* pc = entry */
    SPTBL[n] = (unsigned)ctx;
    OUTROUTE[n] = 0;
    PROC_CLEAR_BLOCKED(n);
    PIDTBL[n] = n;
    return n;
}

unsigned char kexec_file(const char *fname, const char *arg)
{
    return kexec_argv(fname, arg, (arg && arg[0]) ? 1 : 0);
}

/* krun_wait: start a child and wait for it (#35), as on z80 */
unsigned char krun_wait(const char *fname, const char *argpack, unsigned char argc)
{
    unsigned char n;

    n = kexec_argv(fname, argpack, argc);
    if (n == 0 || n == 0xFF)
        return n;
    while (PIDTBL[n] != 0) {
        if (con_break()) {
            PIDTBL[n] = 0;
            kputchar('\n'); kputchar('^'); kputchar('C'); kputchar('\n');
        }
    }
    return 1;
}

unsigned char kload_driver(void)
{
    *(volatile unsigned char *)KW_FDINITED = 0;   /* #92: the DRIVER (in ROM) sets its fd table up again */
    return 0;
}
#elif defined(ARCH_M6502_NES)
/* ---- NES (arch/m6502/nes): a block is one 8KB bank of the cartridge RAM, at 0x6000 ----
 *   As on the Game Boy, with these differences:
 *     - the kernel's own bank (0) is at the same address, and FatFs runs from it (the overlay slot): the kernel
 *       never sees a command's memory. What goes into the new bank passes through nes_bridge (console RAM),
 *       32 bytes at a time
 *     - every task has 64 bytes of the 6502's stack page (arch crt0.s); the first context is put there
 *     - argv[] and its strings take only what they need, at the top of the block: a block is small, and the
 *       shell fills its own. The command's header says where its memory ends (0x10, its crt0cmd.s).
 *   Inside the block: header 0x00-0x1F, entry 0x20 (A = argc, X / Y = the address of argv[]). */
#define PIDTBL   ((volatile unsigned char *)KW_PIDTAB)
#define SPTBL    ((volatile unsigned int  *)KW_SPTBL)
#define OUTROUTE ((volatile unsigned char *)KW_OUTROUTE)
#define HDR_MEMEND 0x10                  /* the end of the command's memory (code, data, statics) */
#define HDR_ARGV   0x12                  /* the kernel writes the address of argv[] here */
#define NES_BASE 0x6000u
#define NES_TOP  0x2000u                 /* the size of a block */
#define NES_STACK ((volatile unsigned char *)0x0100)    /* the 6502's stack page: 64 bytes for each task */

extern void gb_poke(unsigned char blk, unsigned addr, unsigned char v);
extern void nes_bput(unsigned char blk, unsigned addr, unsigned char n);   /* nes_bridge -> a bank (arch crt0.s) */
extern unsigned char nes_bridge[NES_BRIDGE];
extern void nes_ovc_drop(unsigned char blk);

/* The parts of kexec_argv are functions of their own, so that the memory of one is free again for the next
 * (the locals are static, arch tools/cstack.py). */
static FIL nes_fp;
static unsigned nes_memend;              /* of the command being loaded */

/* the file into the block; 0 = it does not fit */
static unsigned char nes_load(unsigned char n)
{
    UINT br;
    unsigned dst = NES_BASE;

    if (f_size(&nes_fp) > NES_TOP)
        return 0;
    nes_memend = 0;
    do {
        br = 0;
        f_read(&nes_fp, nes_bridge, NES_BRIDGE, &br);
        if (dst == NES_BASE)
            nes_memend = nes_bridge[HDR_MEMEND] | ((unsigned)nes_bridge[HDR_MEMEND + 1] << 8);
        nes_bput(n, dst, (unsigned char)br);
        dst += br;
    } while (br == NES_BRIDGE);
    if (nes_memend < dst)
        nes_memend = dst;
    gb_poke(n, NES_BASE + HDR_IMGTOP, (unsigned char)(NES_TOP & 0xFF));
    gb_poke(n, NES_BASE + HDR_IMGTOP + 1, (unsigned char)(NES_TOP >> 8));
    gb_poke(n, NES_BASE + HDR_NBLK, 1);
    return 1;
}

/* argv[] and its strings at the top of the block (argpack is in the kernel's bank or in the ROM): the strings
 * end at the top, argv[] is below them. Returns the address of argv[], 0 = no room above the command's memory. */
static unsigned nes_args(unsigned char n, const char *argpack, unsigned char nv)
{
    unsigned char k;
    unsigned len = 0, av, str, i;

    for (k = 0; k < nv && argpack; k++) {
        while (argpack[len])
            len++;
        len++;
    }
    str = NES_BASE + NES_TOP - len;
    av = str - 2u * (nv + 1u);
    if (av < nes_memend)
        return 0;
    for (i = 0; i < len; i++)
        gb_poke(n, str + i, argpack[i]);
    i = 0;
    for (k = 0; k < nv; k++) {
        gb_poke(n, av + 2u * k, (unsigned char)((str + i) & 0xFF));
        gb_poke(n, av + 2u * k + 1, (unsigned char)((str + i) >> 8));
        while (argpack && argpack[i])
            i++;
        i++;
    }
    gb_poke(n, av + 2u * nv, 0);
    gb_poke(n, av + 2u * nv + 1, 0);
    /* the command may use its memory up to here (arch rt.c getxsize) */
    gb_poke(n, NES_BASE + HDR_ARGV, (unsigned char)(av & 0xFF));
    gb_poke(n, NES_BASE + HDR_ARGV + 1, (unsigned char)(av >> 8));
    return av;
}

unsigned char kexec_argv(const char *fname, const char *argpack, unsigned char argc)
{
    unsigned char n, top;
    unsigned av;

    if (f_open(&nes_fp, fname, FA_READ) != FR_OK)
        return 0xFF;
    for (n = PROC_BLK_LO; n < PROC_BLK_HI; n++)
        if (PIDTBL[n] == 0)
            break;
    if (n < PROC_BLK_HI)
        nes_ovc_drop(n);                        /* arch crt0.s: the overlays kept in that bank are gone */
    if (n == PROC_BLK_HI || !nes_load(n)) {     /* no free block / the file does not fit in one */
        f_close(&nes_fp);
        return 0;
    }
    f_close(&nes_fp);
    if (argc > 31) argc = 31;
    av = nes_args(n, argpack, argc);
    if (!av)
        return 0;
    ps_note(n, fname, argpack, argc);

    /* the first context, as kyield leaves one (arch crt0.s): it "returns" to the entry */
    top = (unsigned char)(0xFF - n * 64);
    NES_STACK[top]     = (unsigned char)((NES_BASE + 0x20 - 1) >> 8);
    NES_STACK[top - 1] = (unsigned char)((NES_BASE + 0x20 - 1) & 0xFF);
    NES_STACK[top - 2] = 0;                       /* P */
    NES_STACK[top - 3] = argc;                    /* A */
    NES_STACK[top - 4] = (unsigned char)(av & 0xFF);   /* X */
    NES_STACK[top - 5] = (unsigned char)(av >> 8);     /* Y */
    NES_STACK[top - 6] = n;                       /* the bank mapped: its own */
    SPTBL[n] = top - 7;
    OUTROUTE[n] = 0;
    PROC_CLEAR_BLOCKED(n);
    PIDTBL[n] = n;
    return n;
}

unsigned char kexec_file(const char *fname, const char *arg)
{
    return kexec_argv(fname, arg, (arg && arg[0]) ? 1 : 0);
}

/* krun_wait: start a child and wait for it (#35), as on z80 */
unsigned char krun_wait(const char *fname, const char *argpack, unsigned char argc)
{
    unsigned char n;

    n = kexec_argv(fname, argpack, argc);
    if (n == 0 || n == 0xFF)
        return n;
    while (PIDTBL[n] != 0) {
        if (con_break()) {
            PIDTBL[n] = 0;
            kputchar('\n'); kputchar('^'); kputchar('C'); kputchar('\n');
        }
    }
    return 1;
}

unsigned char kload_driver(void)
{
    *(volatile unsigned char *)KW_FDINITED = 0;   /* the DRIVER (in ROM) sets its fd table up again */
    return 0;
}
#else

#define PIDTBL  ((volatile unsigned char *)0x8400)   /* pid_tbl[n]  0=free    */
#define SPTBL   ((volatile unsigned int  *)0x8408)   /* sp_tbl[n]   saved SP  */
#define OUTROUTE ((volatile unsigned char *)0x851A)  /* out_route[n] (kmem.h) */
#define BLKBASE(n) (0x8000u + (unsigned)(n) * 0x1000u)

#define PID_DRIVER   0xFE    /* block1 常駐ドライバ予約(kmem.h/crt0.s と一致) */
#define PID_CONT     0xFD    /* 4KB 超プロセスの継続ブロック(kmem.h/crt0.s と一致) */
/* ブロック割当の方針(kmem.h の PROC_BLK_* が唯一の定義場所)。
 *   **1 プロセスが取れるブロック数に政策上の上限は置かない。** 必要なだけ
 *   要求でき、連続した空きが無ければそれをもってエラーを返す。固定上限を
 *   置くと載るメモリが増えたときに追従できず、環境の伸縮性が失われる。
 *   以前ここには MAX_PROC_BLK=4 という定数があり、さらに要求超過を黙って
 *   切り詰めていた。要求より狭い枠で起動して隣のプロセスを踏むので、
 *   エラーを返すより悪い挙動だった。 */

#define CMD_ENTRY   0x20     /* crt0cmd _start = base + 0x20 */
#define RELOC_OFF   0x29     /* 旧 iy_reg bin のフォールバック単一 reloc    */
#define CTX_WORDS   7        /* iy,ix,hl,de,bc,af,PC                       */

/* z80-tkboard 実機プローブ [k2]〜[k6](2026-09-19 のブリングアップで使用)。
 * sh.bin のロード各段(サイズ・ブロック・読込バイト数・sp/pc・入口の実 RAM
 * 読み戻し)を出す。再度使う時は 1 に。ROM が 0x8000 ハード上限なので、
 * 足りなければ他の機能を一時的に外すこと。 */
#define KEXEC_PROBE 0
#define BLK_SIZE    0x1000u

/* kexec_argv: FAT 上の fname をロードして起動。argv[] を渡せる版。
 *   イメージが 1 ブロック(4KB)に収まらなければ、空いている連続ブロックを
 *   必要数だけ 1 プロセスに割り当てる(先頭ブロックの位置は固定ではなく、
 *   最初に見つかった連続空き run の先頭)。2 個目以降は pid_tbl[]=PID_CONT
 *   でマークし、先頭ブロックと同時に解放する。IY は先頭ブロック base のまま
 *   (iy_reg 変換は無改造。IY+offset はプロセス空間内で 64K 桁上がりしない)。
 *
 *   argpack = NUL 区切りトークン列 "tok0\0tok1\0…"(argc 個)。sh がパスの
 *   絶対化・クォート処理まで済ませて渡す。argc==0 なら argpack は無視。
 *
 *   プロセス最終ブロック(top = base + nblk*0x1000)への配置:
 *     [top-0x140, top-0x100)  argv[] 絶対ポインタ配列(32 枠、末尾 NULL)
 *     [top-0x100, top-0x12)   トークン文字列プール(argpack をそのままコピー)
 *     [top-0x0E,  top)        偽コンテキスト seed(7 word)
 *   crt0cmd _start は SP=top-0x140、HL=argc / DE=&argv[0] / BC=nblk を受け取る。
 *
 * 戻り: 2..7=先頭block, 0=連続空き無し/サイズ過大, 0xFF=ファイル無し */
unsigned char kexec_argv(const char *fname, const char *argpack, unsigned char argc)
{
    unsigned char n, k, nblk, span, nv, xblk;
    unsigned base, sp, top, imgtop;
    unsigned long fsz, lim;
    UINT br;
    FIL fp;
    volatile unsigned *ctx;
    unsigned char hdr[HDR_SIZE];

    FS_ENTER();                         /* until the file is closed: no switch to another process (kmem.h) */
    if (f_open(&fp, fname, FA_READ) != FR_OK) {
        FS_LEAVE();
        return 0xFF;
    }
#if KEXEC_PROBE && defined(ARCH_Z80BOARD)
    kprintf("[k2 sz=%u]", (unsigned)f_size(&fp));
#endif

    /* #38: 先頭 32B の予約ヘッダを読む(crt0 の `.ds 0x20`)。
     *   'T','Z' のマグマークがあれば hdr[HDR_XBLK] が「像とは別に欲しい
     *   ブロック数」。大きな作業領域(vi の本文バッファ等)を像に含めずに
     *   確保するための宣言 ── 像に持たせるとファイルが太り、ロードも遅く、
     *   何より 4KB 単位の切り上げで無駄が出る。
     *   マグ無し(= 従来の .BIN は全部ゼロ)なら xblk=0 で従来どおり。
     *   ここは **シークしない**: 読んだ 32B はそのまま base へ置き、続きを
     *   base+32 から読む(FDC は巻き戻しに弱い。[[cpmsim-di-fatfs-hang]])。 */
    br = 0;
    f_read(&fp, hdr, HDR_SIZE, &br);
    xblk = 0;
    if (br == HDR_SIZE && hdr[HDR_MAG0] == 'T' && hdr[HDR_MAG1] == 'Z') {
        xblk = hdr[HDR_XBLK];
        /* ★ここで切り詰めない。載らなければ下で連続空き探索が失敗し、
         * kexec_argv が 0 を返して sh がエラーを出す。 */
    }

    /* 必要ブロック数 = ceil((size + 予約) / 4KB)。
     *   予約 0x140 = 最終ブロック上端 [top-0x140, top) の argv[] 配列 + 文字列
     *   プール + 偽コンテキスト seed、および crt0 _start が張る初期 SP(=top-0x140)分。
     *   これを足さないとイメージ末尾(_DATA)がこの領域を踏み潰す。ちょうど
     *   3777..4096B 級のコマンド(iy_reg 由来で肥大しがちな tzcc 製など)で表面化し、
     *   argv 文字列やスタックが壊れてハング/Op-code trap になる。
     *
     *   ★以前は「上限固定の比較ラダー」で求めていたが、上限をコードに
     *     焼き込むと枠数が増えたときにここも直す必要があり、直し忘れると
     *     静かに頭打ちになる。4KB ずつ足す素直なループへ変えた ── z80 に
     *     除算命令が無いのでラダーにしていた事情はループでも満たせる
     *     (加算と比較だけ)。**枠数が変わってもこの関数は無修正**。 */
    fsz  = f_size(&fp) + 0x140UL;
    nblk = 1;
    lim  = (unsigned long)BLK_SIZE;
    while (lim < fsz && nblk < PROC_BLK_N) { lim += (unsigned long)BLK_SIZE; nblk++; }
    if (lim < fsz) goto nofit;                   /* 物理枠(6 個)に載らない */

    /* 像が占めるブロック数を控えてから、追加ブロックを足す。
     * 追加分は **像の後ろ**に付く(base + imgtop から)。
     * xblk は切り詰めない。載らなければここでエラーにする。 */
    imgtop = nblk * BLK_SIZE;
    nblk = nblk + xblk;
    if (nblk > PROC_BLK_N) goto nofit;                   /* 物理的に載らない */

    /* プロセス枠(block2 以降)を走査し、pid_tbl==0 が nblk 個連続する
     * 最初の場所を先頭ブロック n とする(1 個だけなら従来どおり先頭空き)。 */
    span = 0;
    n = PROC_BLK_HI;
    for (k = PROC_BLK_LO; k < PROC_BLK_HI; k++) {
        if (PIDTBL[k] == 0) {                     /* a stopped process frees its PID_CONT blocks itself (kill_proc) */
            span++;
            if (span == nblk) { n = k + 1 - nblk; break; }
        } else {
            span = 0;
        }
    }
    if (n == PROC_BLK_HI) {                             /* nblk 連続の空きが無い */
nofit:
        f_close(&fp);
        FS_LEAVE();
        return 0;
    }

    base = BLKBASE(n);
    top  = nblk * BLK_SIZE;                   /* プロセス空間サイズ(base+top=上端) */
#if KEXEC_PROBE && defined(ARCH_Z80BOARD)
    kprintf("[k3 blk=%u n=%u]", (unsigned)nblk, (unsigned)n);
#endif
    {
        unsigned char *dst = (unsigned char *)base;
        /* 先に読んだ 32B のヘッダを置き、続きをその後ろへ。シークしない。 */
        for (k = 0; k < HDR_SIZE; k++)
            dst[k] = hdr[k];
        f_read(&fp, dst + HDR_SIZE, imgtop - HDR_SIZE, &br);
#if KEXEC_PROBE && defined(ARCH_Z80BOARD)
        kprintf("[k4 br=%u]", (unsigned)br);   /* 実際に読めたバイト数 */
#endif
        /* #38: 追加ブロックは初期化しない(使う側が自分で埋める)。
         * ゼロクリアすると 4KB の memset がロード毎に乗るため。 */

        /* ロード時情報をヘッダの空き部へ書き戻す。プログラムはここを読んで
         * 自分の作業領域を知る(getxbase() = base + [HDR_IMGTOP])。
         * ヘッダ 0x00-0x1F は crt0 の `.ds 0x20` で誰も使っていない死に領域。 */
        dst[HDR_IMGTOP]     = (unsigned char)(imgtop & 0xFF);
        dst[HDR_IMGTOP + 1] = (unsigned char)(imgtop >> 8);
        dst[HDR_NBLK]       = nblk;
    }

    /* ps 用のコマンド名/引数(ps_note、ファイル先頭参照)。 */
#ifndef SD_DEBUG
    ps_note(n, fname, argpack, argc);
#endif
    f_close(&fp);
    FS_LEAVE();

    /* アドレスパッチ(reloc)は完全廃止。IYレジスタをベースアドレスとして実行する */

    /* --- argv[] 配列 + トークン文字列プールを最終ブロックへ構築 ---
     *   pool と argpack は同一レイアウト(NUL 区切り)なので、単一 index di で
     *   両者を歩けば良い。pool は 0xEE B 上限で切り詰め(LINE_MAX=48 由来なら十分)。 */
    {
        char     *pool = (char *)(base + top - 0x100);
        unsigned *av   = (unsigned *)(base + top - 0x140);
        unsigned  di   = 0;

        nv = argc;
        if (nv > 31) nv = 31;                 /* argv[] は 32 枠(末尾 NULL 込み) */
        for (k = 0; k < nv; k++) {
            av[k] = (unsigned)(pool + di);
            if (argpack) {
                while (argpack[di] && di < 0xEE) {
                    pool[di] = argpack[di];
                    di++;
                }
            }
            pool[di++] = '\0';               /* このトークンを終端(argpack と同レイアウト) */
        }
        av[nv] = 0;                          /* argv[argc] = NULL */
    }

    /* 偽コンテキスト(最終ブロック上端 -14)。crt0cmd _start が
     * HL=argc / DE=&argv[0] / BC=nblk を受け、SP を最終ブロック側へ張り直す。 */
    sp  = base + top - CTX_WORDS * 2;
    ctx = (volatile unsigned *)sp;
    ctx[0] = base;                 /* iy = base */
    ctx[1] = 0;                    /* ix */
    ctx[2] = nv;                   /* hl = argc */
    ctx[3] = base + top - 0x140;   /* de = &argv[0](絶対) */
    /* #38: crt0 へ渡すのは **合計ブロック数**(従来どおり)。
     *   一度「追加ブロックを丸ごと空けたいから像のブロック数を渡す」形にしたが、
     *   それだと SP が像の直上に来て、像が上限ギリギリのとき **スタックが
     *   数十バイトしか残らない**(vi で実測 28B → 即破壊)。invariant は単純な
     *   方がよい: **SP と argv[] は常にプロセス最上端**。追加ブロックは
     *   「像とスタックの間に増えた空き」で、使う側は従来と同じ規則
     *   ([[kexec-block-headroom]])で上端に余白を残す。 */
    ctx[4] = nblk;                 /* bc = 合計ブロック数 */
    ctx[5] = 0;                    /* af */
    ctx[6] = base + CMD_ENTRY;     /* PC = base + 0x20 */
    SPTBL[n]  = sp;
    OUTROUTE[n] = 0;
#if KEXEC_PROBE && defined(ARCH_Z80BOARD)
    /* m= は入口(base+0x20)の先頭 2 バイトを実 RAM から読み戻した値。
     * crt0sh の _start 先頭と一致すれば像は正しく RAM に載っている
     * (push de / pop ix なら 213,221。S プローブ有効時は 62,83)。 */
    kprintf("[k5 sp=%u pc=%u m=%u,%u]", (unsigned)sp, (unsigned)ctx[6],
            (unsigned)*(volatile unsigned char *)(base + CMD_ENTRY),
            (unsigned)*(volatile unsigned char *)(base + CMD_ENTRY + 1));
#endif
    PROC_CLEAR_BLOCKED(n);                      /* #72: 前の占有者の park 状態を持ち越さない */
    PIDTBL[n] = n;                              /* 先頭ブロック = 実 PID */
    for (k = 1; k < nblk; k++)
        PIDTBL[n + k] = PID_CONT;               /* 継続ブロックを予約 */
#if KEXEC_PROBE && defined(ARCH_Z80BOARD)
    kprintf("[k6]");                            /* PCB 登録完了 = スケジューラ待ち */
#endif
    return n;
}

/* kexec_file: 旧 2 引数入口。arg 全体を 1 トークンとして argv 化する
 *   (init.c の sh 起動など、後方互換用)。 */
unsigned char kexec_file(const char *fname, const char *arg)
{
    return kexec_argv(fname, arg, (arg && arg[0]) ? 1 : 0);
}

/* ------------------------------------------------------------------
 * krun_wait: 子を起動して **終了まで待つ**(同期実行)。#35
 *
 *   これまで kexec_argv を呼べたのは sh だけで、普通のコマンドは子を持てなかった
 *   (doc の「機能分割 + exec」が未実装だった理由)。待ちループを各コマンドに
 *   書かせると PIDTBL の絶対番地と Ctrl+C 処理が全員にコピーされるので、
 *   カーネル側に 1 本だけ置く。sh の前景待ちと同じ作り。
 *
 *   tizix にメモリ保護は無い(意図的)。よって **子は親のバッファを絶対アドレスで
 *   直接書ける** ── 大きなプログラムを「本体 + コマンド」に割り、重い処理だけを
 *   子プロセスへ出して同じバッファを更新する構成が取れる。アドレスは argv に
 *   10 進文字列で渡す(argv は NUL 区切りの文字列列なので数値は文字列で運ぶ)。
 *
 *   注意: 子の .BIN は毎回 FAT から読み込まれる。1 打鍵ごとに呼ぶような
 *   使い方はしないこと(実機のフロッピでは数十 ms 掛かる)。
 *
 *   戻り: 1=正常に起動して終了した / 0=空きブロック不足 / 0xFF=ファイル無し
 * ------------------------------------------------------------------ */
unsigned char krun_wait(const char *fname, const char *argpack, unsigned char argc)
{
    unsigned char n;

    n = kexec_argv(fname, argpack, argc);
    if (n == 0 || n == 0xFF)
        return n;                       /* 空き無し / ファイル無し */

    while (PIDTBL[n] != 0) {            /* 前景待ち(sh の exec_external と同じ)*/
        if (con_break()) {              /* Ctrl+C → 子を刈る */
            kill_proc(n);
            kputchar('\n'); kputchar('^'); kputchar('C'); kputchar('\n');
        }
    }
    return 1;
}

/* ------------------------------------------------------------------
 * kload_driver: DRIVER.BIN を block1(0x9000) へロードする。
 *
 *   常駐ドライバは外部コマンドと違い:
 *     - 再配置しない。0x9000 固定基点でリンクされる(reloc 不要)。
 *       DRIVER 先頭は 16B 間隔のジャンプベクタ表(BIOS チック):
 *         0x9000 jp <putc実処理>   ; ベクタ0
 *         0x9010 jp <getc実処理>   ; ベクタ1
 *         0x9020 ...               ; 将来
 *       hello 等ユーザーコードはこの固定番地を叩く。実処理の飛び先は
 *       DRIVER 内部の成り行き。根っこは kputchar(0x003E)/kgetchar(0x0041)。
 *     - スケジューラに載せない。呼ばれたら jp してくるだけの飛び地。
 *       PCB(block1)は crt0.s が PID_DRIVER で予約済み。ここでは触らない。
 *     - iy を使わない。コンテキストを持たないので seed も張らない。
 *
 *   シェル起動時(builtin_init)に一度だけ呼ぶ。
 *   戻り: 0=成功, 0xFF=DRIVER.BIN が無い/読めない。
 *   失敗時、呼び出し側(builtin_init)はエラー表示して停止する。
 *   フォールバック(層1 素通しで埋める)は持たない ── 起動時にドライバが
 *   無いのは構成不備なので、黙って素通しさせず明示エラーにする。
 * ------------------------------------------------------------------ */
#define DRIVER_BLOCK  1
#define DRIVER_BASE   0x9000u

unsigned char kload_driver(void)
{
    UINT br;
    FIL fp;
    FRESULT fr;
    unsigned char *dst = (unsigned char *)DRIVER_BASE;

    /* #92: DRIVER は fd_table(0x8600)を「fd_inited(0x86F0)== 0x5A なら初期化済み」で判定する。
     * 電源投入時の RAM は不定(cpmsim も乱数で埋める)なので、約 1/256 でゴミが 0x5A になり、
     * fd_table のゴミがそのまま使われて全 fd が「使用中」→ その起動ではどのファイルも開けなかった。
     * DRIVER を載せるたびに未初期化へ戻す。 */
    *(volatile unsigned char *)0x86F0 = 0;

    fr = f_open(&fp, "/bin/driver.bin", FA_READ);
    if (fr != FR_OK)
        return 0xFF;

    br = 0;
    f_read(&fp, dst, 0x1000, &br);   /* block1 全域(<=4KB)へ生ロード。reloc 無し */
    f_close(&fp);

    if (br == 0)                      /* 0 バイト = 実体が無い(壊れ) */
        return 0xFF;

    /* #57: ROM(カーネル)と SD(DRIVER.BIN)の版ずれ検出。
     *   DRIVER.BIN は **このカーネルの kernel.map の番地へ -g で直接リンク**
     *   される(user/Makefile FS_SYMS)。カーネルだけ焼き直して SD を古いまま
     *   にすると、DRIVER は新しいカーネルの別の関数の途中を呼び、「ls が動いた
     *   直後に sh: ls: not found」のように無言でおかしくなる(z80-tkboard 実機で実害)。
     *   drv_tbl の後半はカーネル関数の番地そのものなので、ロード直後に 1 つ
     *   突き合わせれば食い違いが分かる。比べるのは con_break(drv_tbl[44]):
     *   **最後にリンクされる io.lib の中**にあるので、それより前のどこかが
     *   1 バイトでもずれれば番地が変わる。ビルド ID を刻む仕組みは要らない。
     *   食い違っても止めない(止めると SD を直す手段も無くなる)。警告だけ出す。
     *   ※ sh.bin や tzcc のコマンドは固定ベクタと drv_tbl しか使わないので
     *     カーネルの番地には依存しない = DRIVER.BIN だけ見れば足りる。 */
    if (((unsigned *)DRIVER_BASE)[44] != (unsigned)con_break)
        kprintf("driver.bin != ROM\n");   /* 短いのは z80-tkboard の ROM 残量のため */

    return 0;                         /* 成功。PCB は crt0.s で PID_DRIVER 予約済み */
}

#endif /* ARCH_X86_IA16 */
