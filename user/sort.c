/* user/sort.c - sort [-n] [-r] [-f] [-u] [FILE]: byte order; -n = leading whole number of any length */
#include "stdio.h"
#include "string.h"
#include "cu.h"
#include "linesel.h"

static int nopt, ropt, fopt;

/* skip blanks, the sign and leading zeros; the number of digits that follow is in nlen, the sign in neg */
static int neg, nlen;
static char *skip(char *s)
{
    while (*s == ' ' || *s == '\t') s++;
    neg = 0;
    if (*s == '-') { neg = 1; s++; }
    while (*s == '0') s++;
    nlen = 0;
    while (s[nlen] >= '0' && s[nlen] <= '9') nlen++;
    if (nlen == 0) neg = 0;
    return s;
}

/* -1 / 0 / 1 */
static int cmp(char *cmp_a, char *cmp_b)
{
    int x, y, sgn, len;

    if (nopt) {                         /* by sign, by number of digits, then digit by digit: any length */
        cmp_a = skip(cmp_a);
        sgn = neg;
        len = nlen;
        cmp_b = skip(cmp_b);
        if (sgn != neg) return sgn ? -1 : 1;
        x = len - nlen;
        for (y = 0; y < len && x == 0; y++) x = (cmp_a[y] & 255) - (cmp_b[y] & 255);
        if (x == 0) return 0;
        if (sgn) x = 0 - x;
        return (x < 0) ? -1 : 1;
    }
    for (;;) {
        x = *cmp_a & 255;
        y = *cmp_b & 255;
        if (fopt) {
            if (x >= 'a' && x <= 'z') x = x - 32;
            if (y >= 'a' && y <= 'z') y = y - 32;
        }
        if (x != y) return (x < y) ? -1 : 1;
        if (x == 0) return 0;
        cmp_a++;
        cmp_b++;
    }
    return 0;
}

static int ls_same(char *ls__a, char *ls__b) { return cmp(ls__a, ls__b) == 0; }

static int before(char *a, unsigned na, char *b, unsigned nb)
{
    int r = cmp(a, b);
    if (r == 0 && !ls_uniq && (nopt || fopt)) {         /* GNU's last resort: the whole line, byte order */
        int sn = nopt;
        int sf = fopt;
        nopt = 0;
        fopt = 0;
        r = cmp(a, b);
        nopt = sn;
        fopt = sf;
    }
    if (r == 0) return na < nb;
    if (ropt) return r > 0;
    return r < 0;
}

int main(int argc, char **argv)
{
    int i = 0;
    int j;
    char c;

    while (i < argc && argv[i][0] == '-' && argv[i][1]) {
        for (j = 1; argv[i][j]; j++) {
            c = argv[i][j];
            if (c == 'n') nopt = 1;
            else if (c == 'r') ropt = 1;
            else if (c == 'f') fopt = 1;
            else if (c == 'u') ls_uniq = 1;
            else { puts("usage: sort [-n] [-r] [-f] [-u] [FILE]"); return 1; }
        }
        i++;
    }
    return ls_run("sort", (i < argc) ? argv[i] : 0, 0);
}
