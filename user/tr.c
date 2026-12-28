/* user/tr.c - tr [-c] [-d] [-s] SET1 [SET2]: stdin to stdout.  Ranges a-z, escapes \n \t \r \\ \NNN, [:upper:] etc.
 *   A character that maps nowhere has 256 in no table: del[] marks SET1, map[] holds the new character. */
#include "stdio.h"
#include "string.h"

static char map[256];
static char in1[256];
static char in2[256];
static char s1[256];
static char s2[256];
static int cset;                        /* the character that nxt() read */
static char *sp;

static void nxt(void)
{
    int v;
    cset = *sp & 255;
    sp++;
    if (cset != 92 || *sp == 0) return;
    if (*sp >= '0' && *sp <= '7') {
        v = 0;
        while (*sp >= '0' && *sp <= '7') { v = v * 8 + (*sp - '0'); sp++; }
        cset = v & 255;
        return;
    }
    cset = *sp & 255;
    sp++;
    if (cset == 'n') cset = 10;
    else if (cset == 't') cset = 9;
    else if (cset == 'r') cset = 13;
}

static int xn;
static char *xd;
static void range(int ran_a, int b)
{
    while (ran_a <= b && xn < 256) { xd[xn] = (char)ran_a; xn++; ran_a++; }
}

/* expand SET text into xd; the length is in xn (NUL can be a member) */
static void expand(char *s, char *d)
{
    int a;
    sp = s;
    xd = d;
    xn = 0;
    while (*sp) {
        if (sp[0] == '[' && sp[1] == ':') {
            a = sp[2];
            if (a == 'u') range('A', 'Z');
            else if (a == 'l') range('a', 'z');
            else if (a == 'd') range('0', '9');
            else if (a == 's') { range(9, 13); range(32, 32); }
            else if (a == 'a') {
                if (sp[4] == 'n') range('0', '9');
                range('A', 'Z');
                range('a', 'z');
            }
            while (*sp && *sp != ']') sp++;
            if (*sp) sp++;
            continue;
        }
        nxt();
        a = cset;
        if (sp[0] == '-' && sp[1]) { sp++; nxt(); range(a, cset); }
        else range(a, a);
    }
}

int main(int argc, char **argv)
{
    int i = 0;
    int j, n1, n2, c;
    int copt = 0;
    int dopt = 0;
    int sopt = 0;
    int prev = -1;

    while (i < argc && argv[i][0] == '-' && argv[i][1]) {
        for (j = 1; argv[i][j]; j++) {
            c = argv[i][j];
            if (c == 'c' || c == 'C') copt = 1;
            else if (c == 'd') dopt = 1;
            else if (c == 's') sopt = 1;
        }
        i++;
    }
    n2 = argc - i;
    if (n2 < 1 || (n2 < 2 && !dopt && !sopt)) {
        puts("usage: tr [-c] [-d] [-s] SET1 [SET2]");
        return 1;
    }
    expand(argv[i], s1);
    n1 = xn;
    for (j = 0; j < 256; j++) { in1[j] = 0; in2[j] = 0; }       /* tzcc does not clear an array */
    for (j = 0; j < n1; j++) in1[s1[j] & 255] = 1;
    if (copt) {
        n1 = 0;
        for (j = 0; j < 256; j++) {
            in1[j] = in1[j] ? 0 : 1;
            if (in1[j]) { s1[n1] = (char)j; n1++; }
        }
    }
    for (j = 0; j < 256; j++) map[j] = (char)j;
    if (n2 > 1) {
        expand(argv[i + 1], s2);
        n2 = xn;
        for (j = 0; j < n2; j++) in2[s2[j] & 255] = 1;
        if (!dopt && n2 > 0)
            for (j = 0; j < n1; j++) map[s1[j] & 255] = s2[(j < n2) ? j : n2 - 1];
    } else if (sopt) {
        for (j = 0; j < 256; j++) in2[j] = in1[j];
    }
    for (;;) {
        c = getchar();
        if (c == EOF || c == 0x04) break;
        c = c & 255;
        if (dopt) { if (in1[c]) continue; }
        else c = map[c] & 255;
        if (sopt && c == prev && in2[c]) continue;
        prev = c;
        putchar(c);
    }
    return 0;
}
