/* user/cksum.c - cksum [FILE...]: the POSIX CRC and the size in bytes.
 *   Bit by bit on four bytes, not on a 32-bit variable: on the Z80 that is both smaller and quicker, with no table. */
#include "stdio.h"
#include "cuf.h"

static void step(unsigned *crc, int ste_c)
{
    unsigned hi = crc[0];
    unsigned lo = crc[1];
    int ste_i;
    unsigned t;

    hi = (hi ^ ((unsigned)(ste_c & 255) << 8)) & 65535;
    for (ste_i = 0; ste_i < 8; ste_i++) {
        t = hi & 32768;
        hi = ((hi << 1) | ((lo >> 15) & 1)) & 65535;
        lo = (lo << 1) & 65535;
        if (t) { hi = hi ^ 1217; lo = lo ^ 7607; }      /* 0x04C11DB7 */
    }
    crc[0] = hi;
    crc[1] = lo;
}

static void one(FILE *f, const char *name)
{
    unsigned crc[2];
    u32 n = 0;
    u32 v;
    int c;

    crc[0] = 0;
    crc[1] = 0;
    for (;;) {
        c = cuf_getc(f);
        if (c == EOF) break;
        step(crc, c);
        n++;
    }
    v = n;
    while (v != 0) { step(crc, (int)(v & 255)); v = v >> 8; }
    v = (u32)(crc[0] ^ 65535);
    v = (v << 16) | (u32)(crc[1] ^ 65535);
    prnuml(v);
    putchar(' ');
    prnuml(n);
    if (name) { putchar(' '); prs(name); }
    putchar('\n');
}

int main(int argc, char **argv)
{
    int i;
    FILE *f;
    int rc = 0;

    if (argc < 1) { one(0, 0); return 0; }
    for (i = 0; i < argc; i++) {
        if (cuf_open("cksum", argv[i], &f) != 0) { rc = 1; continue; }
        one(f, argv[i]);
        if (f != 0) fclose(f);
    }
    return rc;
}
