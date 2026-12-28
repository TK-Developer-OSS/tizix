/* user/od.c - od [-A n] [-v] [-b | -c | -x | -t x1|o1|d1|c] [-N COUNT] [FILE]: the default is octal 16-bit words.
 *   A line equal to the one before is shown as * (not with -v). */
#include "stdio.h"
#define CU_NUM
#include "cu.h"

static char b[16];
static char was[16];

/* v in base (8, 10 or 16), at least w digits */
static void prb(unsigned v, unsigned base, int w)
{
    char d[8];
    int prb_n = 0;
    unsigned r;
    while (v != 0 || prb_n < w) {
        r = v - (v / base) * base;         /* tzcc has no % for the Z80 */
        d[prb_n] = (char)((r < 10) ? '0' + r : 'a' + r - 10);
        v = v / base;
        prb_n++;
    }
    while (prb_n > 0) { prb_n--; putchar(d[prb_n]); }
}

int main(int argc, char **argv)
{
    int i = 0;
    int mode = 'w';                     /* w x = 16-bit octal, hex; o h d c = bytes */
    int vopt = 0;
    int star = 0;
    int first = 1;
    int addr = 1;
    int n, k, c;
    unsigned pos = 0;
    unsigned lim = 65535;
    char *a;
    char o;

    while (i < argc && argv[i][0] == '-' && argv[i][1]) {
        o = argv[i][1];
        if (o == 'c' || o == 'x') { mode = o; i++; continue; }
        if (o == 'b') { mode = 'o'; i++; continue; }
        if (o == 'v') { vopt = 1; i++; continue; }
        a = argv[i] + 2;
        if (*a == 0) { i++; if (i >= argc) break; a = argv[i]; }
        if (o == 'A') addr = (*a != 'n');
        else if (o == 'N') lim = cu_num(a);
        else if (o == 't') mode = (*a == 'x') ? 'h' : *a;
        else { puts("usage: od [-A n] [-v] [-b | -c | -x | -t x1|o1|d1|c] [-N COUNT] [FILE]"); return 1; }
        i++;
    }
    if (cu_open("od", (i < argc) ? argv[i] : 0) != 0) return 1;
    for (;;) {
        n = 0;
        while (n < 16 && lim != 0) {
            c = cu_getc();
            if (c == EOF) break;
            b[n] = (char)c;
            n++;
            lim--;
        }
        if (n == 0) break;
        if (n == 16 && !first && !vopt) {
            for (k = 0; k < 16; k++) if (b[k] != was[k]) break;
            if (k == 16) { if (!star) puts("*"); star = 1; pos = pos + 16; continue; }
        }
        star = 0;
        first = 0;
        for (k = 0; k < 16; k++) was[k] = b[k];
        if (addr) prb(pos, 8, 7);
        for (k = 0; k < n; k++) {
            c = b[k] & 255;
            if (mode == 'w') {
                if (k & 1) continue;
                putchar(' ');
                if (k + 1 < n) c = c | ((b[k + 1] & 255) << 8);
                prb((unsigned)c & 65535, 8, 6);
            } else if (mode == 'x') {
                if (k & 1) continue;
                putchar(' ');
                if (k + 1 < n) prb((unsigned)(b[k + 1] & 255), 16, 2); else prs("00");
                prb((unsigned)c, 16, 2);
            } else if (mode == 'h') { putchar(' '); prb((unsigned)c, 16, 2); }
            else if (mode == 'd') {
                putchar(' ');
                if (c > 127) { c = 256 - c; if (c < 100) putchar(' '); if (c < 10) putchar(' '); putchar('-'); }
                else { putchar(' '); if (c < 100) putchar(' '); if (c < 10) putchar(' '); }
                prnum((unsigned)c);
            } else if (mode == 'c') {
                if (c == 0) prs("  \\0");
                else if (c == 7) prs("  \\a");
                else if (c == 8) prs("  \\b");
                else if (c == 9) prs("  \\t");
                else if (c == 10) prs("  \\n");
                else if (c == 11) prs("  \\v");
                else if (c == 12) prs("  \\f");
                else if (c == 13) prs("  \\r");
                else if (c < 32 || c > 126) { putchar(' '); prb((unsigned)c, 8, 3); }
                else { prs("   "); putchar(c); }
            } else { putchar(' '); prb((unsigned)c, 8, 3); }
        }
        putchar('\n');
        pos = pos + (unsigned)n;
    }
    if (addr) { prb(pos, 8, 7); putchar('\n'); }
    cu_close();
    return 0;
}
