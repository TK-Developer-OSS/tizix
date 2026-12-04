/*
 * tizix_sm83.c - tzcc の生成アセンブリ(Z80)を SM83(ゲームボーイ)の位置独立コードへ変換する。
 *   --tizix-user-sm83   設計: arch/z80-gb/mbc3a/doc/tzcc-sm83.md
 *
 * tizix.c(IY 相対 PIC)と同じ立場の「tzcc 内蔵の後段」。Z80 では IY が基準番地だったが、SM83 には
 * IX も IY も無いので **BC が基準番地**(カーネルが最初の文脈で与え、コマンドは書き換えない)。
 *   全ラベルは 0 基準オフセット(sdldgb -b _CODE=0)。番地を作る箇所で実行時に BC を足す。
 *
 *   ld hl, #label          -> ld hl,#label / add hl,bc
 *   ld hl,(var) / ld a,(var), ld (var),hl / a  -> 番地を作って (hl) 経由
 *   call _f                -> ld hl,#_f / add hl,bc / rst 0x08          (0x0008 = jp (hl))
 *   jp [cc,] L             -> jr [cc,] L   (範囲外は jrfix_sm83.py が call __fjmp / .dw L にする)
 *   ex de,hl               -> push hl / ld h,d / ld l,e / pop de
 *   sbc hl,de              -> 続く分岐の条件(z/nz か c/nc か)に合わせて 8bit 2 本で組む
 *   ld r,D(ix) (入口の仮引数) -> ldhl sp,#D で SP 相対(tizix.c と同じく入口でしか使われない前提)
 *   pop bc / b,c を使う long の演算 -> そのまま(BC を潰す)。直後の BC を使わない行の前で
 *                              HRAM の基準番地 gb_base(0xFF80)から BC を戻す
 * 触らないもの: jr / ret / push / pop(af,hl,de) / 数値即値 / .db .dw .ascii .ds / ラベル定義
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "tizix.h"

#define GB_BASE_LO  "0x80"      /* HRAM: gb_base(2 バイト)。arch/z80-gb/mbc3a/crt0.s と一致 */
#define GB_BASE_HI  "0x81"

static int g_err = 0;
int g_sm83_xip = 0;             /* --sm83-xip: コードは ROM の固定番地(絶対)、BC は変数と文字列(RAM)の基準だけ */
static int g_dirty = 0;         /* BC を作業に使って、基準番地が壊れている */

static const char *skipws(const char *p) {
    while (*p == ' ' || *p == '\t') p++;
    return p;
}

static int is_label_def(const char *p) {
    const char *c = strchr(p, ':');
    const char *sp = strpbrk(p, " \t");
    return c && (!sp || c < sp);
}

/* operand が「基準番地を足すべきセグメント内ラベル」か。数値 / 文字定数は false。 */
static int is_reloc(const char *op) {
    while (*op == ' ' || *op == '\t' || *op == '#' || *op == '(') op++;
    if (*op == '-' || *op == '+' || isdigit((unsigned char)*op)) return 0;
    if (*op == '\'' || *op == '"') return 0;
    if (isalpha((unsigned char)*op) || *op == '_' || *op == '.') return 1;
    return 0;
}

/* 基準番地(BC)を足すラベルか。XIP ではコードは絶対番地なので、変数(var_)と文字列(str_)だけ。 */
static int is_base_reloc(const char *op) {
    if (!is_reloc(op)) return 0;
    if (!g_sm83_xip) return 1;
    while (*op == ' ' || *op == '\t' || *op == '#' || *op == '(') op++;
    return !strncmp(op, "var_", 4) || !strncmp(op, "str_", 4);
}

/* 行を mnemonic と operands に分ける(operands は前後の空白を除く)。 */
static void split(const char *line, char *m, size_t mn, char *ops, size_t on) {
    const char *p = skipws(line);
    size_t i = 0;
    while (*p && *p != ' ' && *p != '\t' && i < mn - 1) m[i++] = *p++;
    m[i] = '\0';
    p = skipws(p);
    i = 0;
    while (*p && *p != ';' && i < on - 1) ops[i++] = *p++;
    while (i > 0 && (ops[i - 1] == ' ' || ops[i - 1] == '\t')) i--;
    ops[i] = '\0';
}

/* operands に BC(bc / b / c)が現れるか。jr/jp/call/ret の先頭の c は条件なので数えない。 */
static int uses_bc(const char *m, const char *ops) {
    int cond_first = (!strcmp(m, "jr") || !strcmp(m, "jp") || !strcmp(m, "call") || !strcmp(m, "ret"));
    const char *p = ops;
    int first = 1;
    while (*p) {
        if (isalnum((unsigned char)*p) || *p == '_') {
            char tok[64]; int i = 0;
            while ((isalnum((unsigned char)*p) || *p == '_') && i < 63) tok[i++] = *p++;
            tok[i] = '\0';
            if (!(first && cond_first) && (!strcmp(tok, "bc") || !strcmp(tok, "b") || !strcmp(tok, "c"))) return 1;
            first = 0;
        } else {
            p++;
        }
    }
    return 0;
}

/* A とフラグを保つ(long の 8bit 連鎖はキャリーを持ち回る) */
static void restore_bc(FILE *o) {
    fputs("    push af\n    ldh a, (" GB_BASE_LO ")\n    ld c, a\n    ldh a, (" GB_BASE_HI ")\n    ld b, a\n    pop af\n", o);
    g_dirty = 0;
}

/* この行は基準番地(BC)を使うか、制御が他へ移るか(= BC が壊れたままでは困る点) */
static int needs_base(const char *m, const char *ops) {
    if (!strcmp(m, "jr") || !strcmp(m, "jp") || !strcmp(m, "call") || !strcmp(m, "ret")) return 1;
    if (!strcmp(m, "ld") && (!strncmp(ops, "hl, (var_", 9) || !strncmp(ops, "a, (var_", 8) || !strncmp(ops, "(var_", 5)))
        return 1;
    if (!strcmp(m, "ld") && !strncmp(ops, "hl, #", 5) && is_base_reloc(ops + 5)) return 1;
    return 0;
}

/* i 行目の sbc hl,de の後で最初に消費される条件(z/nz/c/nc)。無ければ NULL(値として使う)。 */
static const char *next_cond(char **lines, int n, int i) {
    static char cc[8];
    int j;
    for (j = i + 1; j < n && j <= i + 3; j++) {
        char m[16], ops[160];
        const char *p = skipws(lines[j]);
        if (*p == '\0' || *p == ';') continue;
        split(lines[j], m, sizeof m, ops, sizeof ops);
        if (!strcmp(m, "ld") && strncmp(ops, "hl, #", 5) == 0 && !is_reloc(ops + 5)) continue;
        if (!strcmp(m, "jr") || !strcmp(m, "jp")) {
            const char *c = strchr(ops, ',');
            if (c) {
                size_t k = (size_t)(c - ops);
                if (k < sizeof cc) { memcpy(cc, ops, k); cc[k] = '\0'; return cc; }
            }
        }
        return NULL;
    }
    return NULL;
}

/* "D(ix)" の D */
static int ix_disp(const char *s, int *d) {
    const char *p = skipws(s);
    if (*p != '-' && !isdigit((unsigned char)*p)) return 0;
    *d = atoi(p);
    while (*p == '-' || isdigit((unsigned char)*p)) p++;
    return strncmp(p, "(ix)", 4) == 0;
}

/* ldhl sp,#off は符号付き 8 ビット。届かなければ ld hl,#off / add hl,sp */
static void emit_sp_addr(FILE *o, int off) {
    if (off >= -128 && off <= 127) fprintf(o, "    ldhl sp, #%d\n", off);
    else fprintf(o, "    ld hl, #%d\n    add hl, sp\n", off);
}

/* 1 行を変換。lines[i](改行なし)。pair を消費したら 1 を返す(次の行を飛ばす)。 */
static int xform_line(char **lines, int n, int i, FILE *o) {
    const char *line = lines[i];
    const char *p = skipws(line);
    char m[16], ops[160];

    if (*p == '\0' || *p == ';') { fprintf(o, "%s\n", line); return 0; }

    /* ラベル / ディレクティブ: 合流点やデータの前で基準番地を戻す */
    if (is_label_def(p) || *p == '.') {
        if (g_dirty) restore_bc(o);
        fprintf(o, "%s\n", line);
        return 0;
    }

    split(line, m, sizeof m, ops, sizeof ops);

    /* BC を使う行はそのまま通して「壊れた」印を付ける。それ以外の行の前で基準番地を戻す。 */
    if (uses_bc(m, ops)) {
        if (!strcmp(m, "ret") || !strcmp(m, "call")) { /* 条件付き ret/call の c は uses_bc が除く */ }
        fprintf(o, "%s\n", line);
        g_dirty = 1;
        return 0;
    }
    if (g_dirty && needs_base(m, ops)) restore_bc(o);

    /* ---- 入口の仮引数読み(IX 枠)---- */
    if (!strcmp(m, "ld") && !strcmp(ops, "ix, #0")) return 0;           /* ld ix,#0 / add ix,sp は不要 */
    if (!strcmp(m, "add") && !strcmp(ops, "ix, sp")) return 0;
    if (!strcmp(m, "ld") && strstr(ops, "(ix)")) {
        char r = ops[0]; int d; const char *q;
        if (ops[1] != ',' || !strchr("lhaed", r)) goto bad;
        q = skipws(ops + 2);
        if (!ix_disp(q, &d)) goto bad;
        /* l,h の対 → HL を直接読む */
        if (r == 'l' && i + 1 < n) {
            char m2[16], o2[160]; int d2;
            split(lines[i + 1], m2, sizeof m2, o2, sizeof o2);
            if (!strcmp(m2, "ld") && !strncmp(o2, "h, ", 3) && ix_disp(skipws(o2 + 3), &d2) && d2 == d + 1) {
                emit_sp_addr(o, d);
                fputs("    ld a, (hl+)\n    ld h, (hl)\n    ld l, a\n", o);
                return 1;
            }
        }
        /* e,d の対 → DE */
        if (r == 'e' && i + 1 < n) {
            char m2[16], o2[160]; int d2;
            split(lines[i + 1], m2, sizeof m2, o2, sizeof o2);
            if (!strcmp(m2, "ld") && !strncmp(o2, "d, ", 3) && ix_disp(skipws(o2 + 3), &d2) && d2 == d + 1) {
                fputs("    push hl\n", o);
                emit_sp_addr(o, d + 2);
                fputs("    ld a, (hl+)\n    ld d, (hl)\n    ld e, a\n    pop hl\n", o);
                return 1;
            }
        }
        /* 1 レジスタだけ */
        fputs("    push hl\n", o);
        emit_sp_addr(o, d + 2);
        fputs("    ld a, (hl)\n    pop hl\n", o);
        if (r != 'a') fprintf(o, "    ld %c, a\n", r);
        return 0;
    }

    /* ---- 変数の読み書き ---- */
    if (!strcmp(m, "ld") && !strncmp(ops, "hl, (var_", 9)) {
        char name[96]; int k = 0; const char *q = ops + 5;           /* "hl, (var_x)" の v から */
        while (*q && *q != ')' && k < 95) name[k++] = *q++;
        name[k] = '\0';
        fprintf(o, "    call ___ldw\n    .dw %s\n", name);
        return 0;
    }
    if (!strcmp(m, "ld") && !strncmp(ops, "a, (var_", 8)) {
        char name[96]; int k = 0; const char *q = ops + 4;           /* "a, (var_x)" の v から */
        while (*q && *q != ')' && k < 95) name[k++] = *q++;
        name[k] = '\0';
        fprintf(o, "    ld hl, #%s\n    add hl, bc\n    ld a, (hl)\n", name);
        return 0;
    }
    if (!strcmp(m, "ld") && !strncmp(ops, "(var_", 5)) {
        char name[96]; int k = 0; const char *q = ops + 1; const char *rhs;
        while (*q && *q != ')' && k < 95) name[k++] = *q++;
        name[k] = '\0';
        rhs = strstr(ops, "), ");
        if (!rhs) goto bad;
        if (rhs[3] == 'h') {
            /* (var) = HL。HL は保つ(代入式の値)。DE は潰す(tizix.c の IX 窓外の経路も同じ) */
            fprintf(o, "    call ___stw\n    .dw %s\n", name);
        } else if (rhs[3] == 'a') {
            fprintf(o, "    call ___stb\n    .dw %s\n", name);
        } else goto bad;
        return 0;
    }
    if (!strcmp(m, "ld") && (strstr(ops, "(_stdin)") || strstr(ops, "(_stdout)") || strstr(ops, "(_stderr)")))
        goto bad;

    /* ---- 番地 ---- */
    if (!strcmp(m, "ld") && !strncmp(ops, "hl, #", 5)) {
        fprintf(o, "%s\n", line);
        if (is_base_reloc(ops + 5)) fputs("    add hl, bc\n", o);
        return 0;
    }
    if (!strcmp(m, "ld") && !strncmp(ops, "de, #", 5) && is_base_reloc(ops + 5)) goto bad;

    /* ---- 呼び出しと分岐 ---- */
    if (!strcmp(m, "call")) {
        if (is_reloc(ops)) {
            if (g_sm83_xip) fprintf(o, "    call %s\n", ops);
            else fprintf(o, "    ld hl, #%s\n    add hl, bc\n    rst 0x08\n", ops);
            return 0;
        }
        goto bad;
    }
    if (!strcmp(m, "jp") && ops[0] != '(') {
        const char *c = strchr(ops, ',');
        const char *t = c ? skipws(c + 1) : ops;
        char cc[8] = "";
        if (c) {
            size_t k = (size_t)(c - ops);
            if (k >= sizeof cc) goto bad;
            memcpy(cc, ops, k); cc[k] = '\0';
        }
        if (!is_reloc(t)) goto bad;
        if (cc[0] && strcmp(cc, "z") && strcmp(cc, "nz") && strcmp(cc, "c") && strcmp(cc, "nc")) goto bad;
        if (cc[0]) fprintf(o, "    jr %s, %s\n", cc, t);
        else       fprintf(o, "    jr %s\n", t);
        return 0;
    }

    /* ---- Z80 にあって SM83 に無い命令 ---- */
    if (!strcmp(m, "ex") && !strcmp(ops, "de, hl")) {
        fputs("    call ___exdh\n", o);
        return 0;
    }
    if (!strcmp(m, "sbc") && !strcmp(ops, "hl, de")) {
        const char *cc = next_cond(lines, n, i);
        if (cc && (!strcmp(cc, "z") || !strcmp(cc, "nz")))
            fputs("    ld a, l\n    sub e\n    ld l, a\n    ld a, h\n    sbc a, d\n    or l\n", o);   /* Z = 16bit 差が 0 */
        else if (cc)
            fputs("    ld a, l\n    sub e\n    ld a, h\n    sbc a, d\n", o);                          /* C = 借り */
        else
            fputs("    ld a, l\n    sub e\n    ld l, a\n    ld a, h\n    sbc a, d\n    ld h, a\n", o); /* 値 */
        return 0;
    }

    /* ---- そのまま通すもの(SM83 にもある形)---- */
    if (!strcmp(m, "ld") || !strcmp(m, "push") || !strcmp(m, "pop") || !strcmp(m, "or") || !strcmp(m, "and") ||
        !strcmp(m, "xor") || !strcmp(m, "sub") || !strcmp(m, "sbc") || !strcmp(m, "add") || !strcmp(m, "adc") ||
        !strcmp(m, "inc") || !strcmp(m, "dec") || !strcmp(m, "cp") || !strcmp(m, "ret") || !strcmp(m, "jr") ||
        !strcmp(m, "srl") || !strcmp(m, "rr") || !strcmp(m, "rl") || !strcmp(m, "sla") || !strcmp(m, "sra") ||
        !strcmp(m, "cpl") || !strcmp(m, "scf") || !strcmp(m, "ccf")) {
        if (strstr(ops, "ix") || strstr(ops, "iy") || strstr(ops, "(ix") ) goto bad;
        fprintf(o, "%s\n", line);
        return 0;
    }

bad:
    fprintf(stderr, "tzcc --tizix-user-sm83: cannot translate '%s'\n", p);
    g_err = 1;
    fprintf(o, "%s\n", line);
    return 0;
}

/* 第 1 段: セグメント内の jp [cc,] LABEL を jr にする(peep.py が見るのは jr の形)。 */
static void pre_line(const char *line, FILE *o) {
    const char *p = skipws(line);
    char m[16], ops[160];
    if (*p && *p != ';' && *p != '.' && !is_label_def(p)) {
        split(line, m, sizeof m, ops, sizeof ops);
        if (!strcmp(m, "jp") && ops[0] != '(') {
            const char *c = strchr(ops, ',');
            const char *t = c ? skipws(c + 1) : ops;
            char cc[8] = "";
            int ok = is_reloc(t);
            if (c) {
                size_t k = (size_t)(c - ops);
                if (k < sizeof cc) { memcpy(cc, ops, k); cc[k] = '\0'; } else ok = 0;
                if (cc[0] && strcmp(cc, "z") && strcmp(cc, "nz") && strcmp(cc, "c") && strcmp(cc, "nc")) ok = 0;
            }
            if (ok) {
                if (cc[0]) fprintf(o, "    jr %s, %s\n", cc, t);
                else       fprintf(o, "    jr %s\n", t);
                return;
            }
        }
    }
    fprintf(o, "%s\n", line);
}

static int rw_file(const char *path, int stage);

int tizix_sm83_pre(const char *path) { return rw_file(path, 1); }
int tizix_sm83_transform(const char *path) { return rw_file(path, 2); }

static int rw_file(const char *path, int stage) {
    FILE *f = fopen(path, "rb");
    long sz;
    char *buf;
    size_t n;
    int nline = 0, cap = 4096, k;
    char **lines;
    FILE *o;

    if (!f) return 1;
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    rewind(f);
    buf = malloc(sz + 2);
    if (!buf) { fclose(f); return 1; }
    n = fread(buf, 1, sz, f);
    buf[n] = '\0';
    fclose(f);

    lines = malloc(sizeof(char *) * cap);
    if (!lines) { free(buf); return 1; }
    {
        char *s = buf;
        while (*s) {
            char *nl = strchr(s, '\n');
            size_t ll;
            if (nl) *nl = '\0';
            ll = strlen(s);
            if (ll && s[ll - 1] == '\r') s[ll - 1] = '\0';
            if (nline == cap) {
                char **t;
                cap *= 2;
                t = realloc(lines, sizeof(char *) * cap);
                if (!t) { free(lines); free(buf); return 1; }
                lines = t;
            }
            lines[nline++] = s;
            if (!nl) break;
            s = nl + 1;
        }
    }

    o = fopen(path, "w");
    if (!o) { free(lines); free(buf); return 1; }
    g_err = 0;
    g_dirty = 0;
    if (stage == 1) {
        for (k = 0; k < nline; k++) pre_line(lines[k], o);
        fclose(o);
        free(lines);
        free(buf);
        return 0;
    }
    fputs("; tzcc --tizix-user-sm83 : SM83 の位置独立コード(基準番地 = BC)へ変換済み\n", o);
    for (k = 0; k < nline; k++) {
        if (xform_line(lines, nline, k, o)) k++;
    }
    if (g_dirty) restore_bc(o);
    fclose(o);
    free(lines);
    free(buf);
    return g_err ? 1 : 0;
}
