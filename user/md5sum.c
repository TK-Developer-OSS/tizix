/* user/md5sum.c - md5sum [FILE...] (RFC 1321) */
#include "stdio.h"
#include "cuf.h"


static const u32 kt[64] = {
    0xd76aa478UL, 0xe8c7b756UL, 0x242070dbUL, 0xc1bdceeeUL,
    0xf57c0fafUL, 0x4787c62aUL, 0xa8304613UL, 0xfd469501UL,
    0x698098d8UL, 0x8b44f7afUL, 0xffff5bb1UL, 0x895cd7beUL,
    0x6b901122UL, 0xfd987193UL, 0xa679438eUL, 0x49b40821UL,
    0xf61e2562UL, 0xc040b340UL, 0x265e5a51UL, 0xe9b6c7aaUL,
    0xd62f105dUL, 0x02441453UL, 0xd8a1e681UL, 0xe7d3fbc8UL,
    0x21e1cde6UL, 0xc33707d6UL, 0xf4d50d87UL, 0x455a14edUL,
    0xa9e3e905UL, 0xfcefa3f8UL, 0x676f02d9UL, 0x8d2a4c8aUL,
    0xfffa3942UL, 0x8771f681UL, 0x6d9d6122UL, 0xfde5380cUL,
    0xa4beea44UL, 0x4bdecfa9UL, 0xf6bb4b60UL, 0xbebfbc70UL,
    0x289b7ec6UL, 0xeaa127faUL, 0xd4ef3085UL, 0x04881d05UL,
    0xd9d4d039UL, 0xe6db99e5UL, 0x1fa27cf8UL, 0xc4ac5665UL,
    0xf4292244UL, 0x432aff97UL, 0xab9423a7UL, 0xfc93a039UL,
    0x655b59c3UL, 0x8f0ccc92UL, 0xffeff47dUL, 0x85845dd1UL,
    0x6fa87e4fUL, 0xfe2ce6e0UL, 0xa3014314UL, 0x4e0811a1UL,
    0xf7537e82UL, 0xbd3af235UL, 0x2ad7d2bbUL, 0xeb86d391UL,
};
static const unsigned char rot[16] = { 7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21 };
struct st { u32 w[16]; u32 h[4]; unsigned char blk[64]; };

/* k = kt, r = rot: as arguments, because iy_reg relocates the address of a table only there */
static void block(struct st *p, const u32 *k, const unsigned char *r)
{
    int blo_i, g, s, blo_j, k_i;
    u32 a, b, blo_c, d, f, blo_t;

    for (blo_i = 0; blo_i < 16; blo_i++) {
        blo_j = blo_i * 4;
        blo_t = 0;
        for (k_i = 0; k_i < 4; k_i++) blo_t = (blo_t << 8) | p->blk[blo_j + 3 - k_i];
        p->w[blo_i] = blo_t;
    }
    a = p->h[0];
    b = p->h[1];
    blo_c = p->h[2];
    d = p->h[3];
    for (blo_i = 0; blo_i < 64; blo_i++) {
        if (blo_i < 16)      { f = (b & blo_c) | (~b & d); g = blo_i; }
        else if (blo_i < 32) { f = (d & b) | (~d & blo_c); g = (5 * blo_i + 1) & 15; }
        else if (blo_i < 48) { f = b ^ blo_c ^ d;          g = (3 * blo_i + 5) & 15; }
        else             { f = blo_c ^ (b | ~d);       g = (7 * blo_i) & 15; }
        blo_t = a + f;
        blo_t = blo_t + k[blo_i];
        blo_t = blo_t + p->w[g];
        s = r[((blo_i >> 4) << 2) | (blo_i & 3)];
        a = d;
        d = blo_c;
        blo_c = b;
        f = blo_t << s;
        blo_t = blo_t >> (32 - s);
        b = b + (f | blo_t);
    }
    p->h[0] = p->h[0] + a;
    p->h[1] = p->h[1] + b;
    p->h[2] = p->h[2] + blo_c;
    p->h[3] = p->h[3] + d;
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
    for (;;) {
        c = cuf_getc(f);
        if (c == EOF) break;
        p->blk[n] = (unsigned char)c;
        n++;
        len++;
        if (n == 64) { block(p, kt, rot); n = 0; }
    }
    p->blk[n] = (unsigned char)128;
    n++;
    if (n > 56) { while (n < 64) { p->blk[n] = 0; n++; } block(p, kt, rot); n = 0; }
    while (n < 64) { p->blk[n] = 0; n++; }
    t = len << 3;
    for (one_i = 56; one_i < 60; one_i++) { p->blk[one_i] = (unsigned char)(t & 255); t = t >> 8; }
    block(p, kt, rot);
    for (one_i = 0; one_i < 4; one_i++) {
        t = p->h[one_i];
        for (j = 0; j < 4; j++) {
            c = (int)(t & 255);
            hex(c >> 4);
            hex(c);
            t = t >> 8;
        }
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
        if (cuf_open("md5sum", argv[i], &f) != 0) { rc = 1; continue; }
        one(f, argv[i], &s);
        if (f != 0) fclose(f);
    }
    return rc;
}
