/* user/join.c - join [-t C] FILE1 FILE2: two files sorted on field 1.
 *   Lines of FILE2 with the same key are matched with one line of FILE1 at a time, so a key may repeat in FILE2 only. */
#include "stdio.h"
#include "string.h"

#define LMAX 160
static char la[LMAX];
static char lb[LMAX];
static int delim;

static int rd(FILE *f, char *d)
{
    int c;
    int rd_k = 0;
    for (;;) {
        c = fgetc(f);
        if (c == EOF) { if (rd_k == 0) return 0; break; }
        if (c == '\n') break;
        if (rd_k < LMAX - 1) { d[rd_k] = (char)c; rd_k++; }
    }
    d[rd_k] = 0;
    return 1;
}

static int klen(char *s)
{
    int kle_k = 0;
    while (s[kle_k] && s[kle_k] != delim) kle_k++;
    return kle_k;
}

int main(int argc, char **argv)
{
    int i = 0;
    int r, ha, hb, ka, kb, k;
    FILE *fa;
    FILE *fb;

    delim = ' ';
    if (argc > 1 && argv[0][0] == '-' && argv[0][1] == 't') {
        if (argv[0][2]) { delim = argv[0][2]; i = 1; }
        else { delim = argv[1][0]; i = 2; }
    }
    if (argc - i != 2) { puts("usage: join [-t C] FILE1 FILE2"); return 1; }
    fa = fopen(argv[i], "r");
    if (fa == 0) { prs("join: cannot open "); puts(argv[i]); return 1; }
    fb = fopen(argv[i + 1], "r");
    if (fb == 0) { fclose(fa); prs("join: cannot open "); puts(argv[i + 1]); return 1; }
    ha = rd(fa, la);
    hb = rd(fb, lb);
    while (ha && hb) {
        ka = klen(la);
        kb = klen(lb);
        r = 0;
        for (k = 0; k < ka && k < kb; k++) {
            if (la[k] != lb[k]) { r = ((la[k] & 255) < (lb[k] & 255)) ? -1 : 1; break; }
        }
        if (r == 0 && ka != kb) r = (ka < kb) ? -1 : 1;
        if (r < 0) { ha = rd(fa, la); continue; }
        if (r == 0) { prs(la); puts(lb + kb); }
        hb = rd(fb, lb);
    }
    fclose(fa);
    fclose(fb);
    return 0;
}
