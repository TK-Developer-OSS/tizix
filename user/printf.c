/* user/printf.c - printf FORMAT [ARG...]: %s %d %i %u %x %o %c %b %%, a width and 0 or -, \n \t \r \\ \NNN.  FORMAT repeats while ARGs last */
#include "stdio.h"
#include "cuf.h"

/* the character after a backslash; *at moves past it */
static int esc(char **at)
{
    char *ep = *at;
    int esc_v;
    int esc_c = *ep;
    if (esc_c >= '0' && esc_c <= '7') {
        esc_v = 0;
        while (*ep >= '0' && *ep <= '7') { esc_v = esc_v * 8 + (*ep - '0'); ep++; }
        *at = ep;
        return esc_v & 255;
    }
    if (esc_c) ep++;
    *at = ep;
    if (esc_c == 'n') return 10;
    if (esc_c == 't') return 9;
    if (esc_c == 'r') return 13;
    if (esc_c == 'a') return 7;
    if (esc_c == 'b') return 8;
    return esc_c;
}

static void fld(char *fld_s, int fld_w, int fld_left, int fld_zero)
{
    int n = 0;
    while (fld_s[n]) n++;
    if (!fld_left) {
        if (fld_zero && *fld_s == '-') { putchar('-'); fld_s++; }
        while (n < fld_w) { putchar(fld_zero ? '0' : ' '); n++; }
    }
    prs(fld_s);
    if (fld_left) while (n < fld_w) { putchar(' '); n++; }
}

static u32 num(char *num_s)
{
    u32 num_v = 0;
    while (*num_s >= '0' && *num_s <= '9') { num_v = (num_v << 3) + (num_v << 1) + (u32)(*num_s - '0'); num_s++; }
    return num_v;
}

int main(int argc, char **argv)
{
    char *f;
    char *s;
    int w, left, zero, k, start, c, minus;
    u32 v, q;
    unsigned base, r;
    int ai;
    char d[12];

    if (argc < 1) { puts("usage: printf FORMAT [ARG...]"); return 1; }
    ai = 1;
    d[11] = 0;
    for (;;) {
        start = ai;
        f = argv[0];
        while (*f) {
            c = *f;
            f++;
            if (c == 92) { putchar(esc(&f)); continue; }
            if (c != '%') { putchar(c); continue; }
            if (*f == '%') { putchar('%'); f++; continue; }
            left = 0;
            zero = 0;
            w = 0;
            while (*f == '-' || *f == '0') { if (*f == '-') left = 1; else zero = 1; f++; }
            while (*f >= '0' && *f <= '9') { w = w * 10 + (*f - '0'); f++; }
            c = *f;
            if (c == 0) break;
            f++;
            s = d + 11;                     /* no ARG: an empty string */
            if (ai < argc) { s = argv[ai]; ai++; }
            if (c == 's') { fld(s, w, left, 0); continue; }
            if (c == 'c') { if (*s) putchar(*s); continue; }
            if (c == 'b') {
                while (*s) {
                    if (*s == 92) { s++; putchar(esc(&s)); }
                    else { putchar(*s); s++; }
                }
                continue;
            }
            base = 10;
            if (c == 'x') base = 16;
            else if (c == 'o') base = 8;
            else if (c != 'd' && c != 'i' && c != 'u') { prs("printf: bad conversion %"); putchar(c); putchar('\n'); return 1; }
            minus = 0;
            if (*s == '-') { minus = 1; s++; }
            v = num(s);
            if (minus && c != 'd' && c != 'i') { v = 0UL - v; minus = 0; }
            k = 11;
            for (;;) {
                q = v;
                r = cuf_div(&q, base);
                k--;
                d[k] = (char)((r < 10) ? '0' + r : 'a' + r - 10);
                v = q;
                if (v == 0) break;
            }
            if (minus) { k--; d[k] = '-'; }
            fld(d + k, w, left, left ? 0 : zero);
        }
        if (ai >= argc || ai == start) break;
    }
    return 0;
}
