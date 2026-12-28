/* user/factor.c - factor NUMBER...: prime factors, up to 4294967295 */
#include "stdio.h"
#include "cuf.h"

/* *n = *n / d, and the remainder.  By halves of 16 bits: a large prime takes 32767 divisions. */
static unsigned div16(u32 *n, unsigned d)
{
#ifdef TZ_SYSCALL
    unsigned r = *n % d;
    *n = *n / d;
    return r;
#else
    unsigned hi = (unsigned)(*n >> 16);
    unsigned lo = (unsigned)*n;
    unsigned r = 0;
    unsigned char i, c;

    if (hi < d) { r = hi; hi = lo; lo = 0; i = 16; }    /* the high half of the quotient is 0 */
    else i = 32;
    while (i--) {
        c = (unsigned char)(r >> 15);
        r = r << 1;
        if (hi & 0x8000) r |= 1;
        hi = hi << 1;
        if (lo & 0x8000) hi |= 1;
        lo = lo << 1;
        if (c || r >= d) { r -= d; lo |= 1; }
    }
    if ((*n >> 16) < d) hi = 0;                         /* 16 rounds: the quotient is in lo */
    *n = ((u32)hi << 16) | lo;
    return r;
#endif
}

int main(int argc, char **argv)
{
    int i;
    unsigned d, r;
    u32 n, q;
    char *s;

    if (argc < 1) { puts("usage: factor NUMBER..."); return 1; }
    for (i = 0; i < argc; i++) {
        n = 0;
        s = argv[i];
        while (*s >= '0' && *s <= '9') { n = (n << 3) + (n << 1) + (u32)(*s - '0'); s++; }
        if (*s || s == argv[i]) { prs("factor: not a number: "); puts(argv[i]); continue; }
        prnuml(n);
        putchar(':');
        d = 2;
        while (n > 1) {
            q = n;
            r = div16(&q, d);
            if (r == 0) { putchar(' '); prnum(d); n = q; continue; }
            if (q <= d) { putchar(' '); prnuml(n); break; }
            if (d == 65535U) { putchar(' '); prnuml(n); break; }        /* 65537 squared is more than 32 bits */
            if (d == 2) d = 3;
            else d = d + 2;
        }
        putchar('\n');
    }
    return 0;
}
