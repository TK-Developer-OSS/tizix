/* user/sha1sum.c - sha1sum [FILE...] (RFC 3174) */
#include "stdio.h"
#include "cuf.h"


/* volatile: gcc would read four bytes as one word and call __bswapsi2, which the commands do not link */
struct st { u32 w[16]; u32 h[5]; volatile unsigned char blk[64]; };

static void block(struct st *p)
{
    int blo_i, blo_j, k_i;
    u32 a, b, blo_c, d, e, f, blo_t;

    for (blo_i = 0; blo_i < 16; blo_i++) {
        blo_j = blo_i * 4;
        blo_t = 0;
        for (k_i = 0; k_i < 4; k_i++) blo_t = (blo_t << 8) | p->blk[blo_j + k_i];
        p->w[blo_i] = blo_t;
    }
    a = p->h[0];
    b = p->h[1];
    blo_c = p->h[2];
    d = p->h[3];
    e = p->h[4];
    for (blo_i = 0; blo_i < 80; blo_i++) {
        blo_j = blo_i & 15;
        if (blo_i > 15) {
            blo_t = p->w[(blo_i + 13) & 15] ^ p->w[(blo_i + 8) & 15];
            blo_t = blo_t ^ p->w[(blo_i + 2) & 15];
            blo_t = blo_t ^ p->w[blo_j];
            p->w[blo_j] = (blo_t << 1) | (blo_t >> 31);
        }
        if (blo_i < 20)      { f = (b & blo_c) | (~b & d); f = f + 0x5a827999UL; }
        else if (blo_i < 40) { f = b ^ blo_c ^ d;          f = f + 0x6ed9eba1UL; }
        else if (blo_i < 60) { f = (b & blo_c) | (b & d);  f = f | (blo_c & d); f = f + 0x8f1bbcdcUL; }
        else             { f = b ^ blo_c ^ d;          f = f + 0xca62c1d6UL; }
        blo_t = (a << 5) | (a >> 27);
        blo_t = blo_t + f;
        blo_t = blo_t + e;
        blo_t = blo_t + p->w[blo_j];
        e = d;
        d = blo_c;
        blo_c = (b << 30) | (b >> 2);
        b = a;
        a = blo_t;
    }
    p->h[0] = p->h[0] + a;
    p->h[1] = p->h[1] + b;
    p->h[2] = p->h[2] + blo_c;
    p->h[3] = p->h[3] + d;
    p->h[4] = p->h[4] + e;
}

static void hex(int v)
{
    v = v & 15;
    putchar((v < 10) ? '0' + v : 'a' + v - 10);
}

static void one(FILE *f, const char *name, struct st *p)
{
    int c, one_i, j;
    int n = 0;
    u32 len = 0;
    u32 t;

    p->h[0] = 0x67452301UL;
    p->h[1] = 0xefcdab89UL;
    p->h[2] = 0x98badcfeUL;
    p->h[3] = 0x10325476UL;
    p->h[4] = 0xc3d2e1f0UL;
    for (;;) {
        c = cuf_getc(f);
        if (c == EOF) break;
        p->blk[n] = (unsigned char)c;
        n++;
        len++;
        if (n == 64) { block(p); n = 0; }
    }
    p->blk[n] = (unsigned char)128;
    n++;
    if (n > 56) { while (n < 64) { p->blk[n] = 0; n++; } block(p); n = 0; }
    while (n < 64) { p->blk[n] = 0; n++; }
    t = len << 3;
    for (one_i = 63; one_i > 59; one_i--) { p->blk[one_i] = (unsigned char)(t & 255); t = t >> 8; }
    block(p);
    for (one_i = 0; one_i < 5; one_i++) {
        t = p->h[one_i];
        for (j = 28; j >= 0; j = j - 4) hex((int)(t >> j));
    }
    prs("  ");
    puts(name);
}

int main(int argc, char **argv)
{
    struct st s;
    FILE *f;
    int i;
    int rc = 0;

    if (argc < 1) { one(0, "-", &s); return 0; }
    for (i = 0; i < argc; i++) {
        if (cuf_open("sha1sum", argv[i], &f) != 0) { rc = 1; continue; }
        one(f, argv[i], &s);
        if (f != 0) fclose(f);
    }
    return rc;
}
