/* user/sum.c - sum [FILE...]: the BSD 16-bit checksum and the size in 1KB blocks */
#include "stdio.h"
#include "cuf.h"

/* fill v up to five digits */
static void pad(u32 v, int c)
{
    if (v < 10000) putchar(c);
    if (v < 1000) putchar(c);
    if (v < 100) putchar(c);
    if (v < 10) putchar(c);
}

static void one(FILE *f, const char *name)
{
    unsigned s = 0;
    u32 n = 0;
    int c;

    for (;;) {
        c = cuf_getc(f);
        if (c == EOF) break;
        n++;
        s = ((s >> 1) | ((s & 1) << 15)) & 65535;
        s = (s + (unsigned)(c & 255)) & 65535;
    }
    pad(s, '0');
    prnum(s);
    n = (n + 1023UL) >> 10;
    putchar(' ');
    pad(n, ' ');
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
        if (cuf_open("sum", argv[i], &f) != 0) { rc = 1; continue; }
        one(f, argv[i]);
        if (f != 0) fclose(f);
    }
    return rc;
}
