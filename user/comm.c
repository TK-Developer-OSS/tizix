/* user/comm.c - comm [-1] [-2] [-3] FILE1 FILE2: two sorted files, line by line */
#include "stdio.h"
#include "string.h"

#define LMAX 160
static char la[LMAX];
static char lb[LMAX];

static int rd(FILE *f, char *d)
{
    int c;
    int k = 0;
    for (;;) {
        c = fgetc(f);
        if (c == EOF) { if (k == 0) return 0; break; }
        if (c == '\n') break;
        if (k < LMAX - 1) { d[k] = (char)c; k++; }
    }
    d[k] = 0;
    return 1;
}

int main(int argc, char **argv)
{
    int i = 0;
    int j, r, ha, hb;
    int no1 = 0;
    int no2 = 0;
    int no3 = 0;
    FILE *fa;
    FILE *fb;

    while (i < argc && argv[i][0] == '-' && argv[i][1]) {
        for (j = 1; argv[i][j]; j++) {
            if (argv[i][j] == '1') no1 = 1;
            else if (argv[i][j] == '2') no2 = 1;
            else if (argv[i][j] == '3') no3 = 1;
        }
        i++;
    }
    if (argc - i != 2) { puts("usage: comm [-1] [-2] [-3] FILE1 FILE2"); return 1; }
    fa = fopen(argv[i], "r");
    if (fa == 0) { prs("comm: cannot open "); puts(argv[i]); return 1; }
    fb = fopen(argv[i + 1], "r");
    if (fb == 0) { fclose(fa); prs("comm: cannot open "); puts(argv[i + 1]); return 1; }
    ha = rd(fa, la);
    hb = rd(fb, lb);
    while (ha || hb) {
        if (!ha) r = 1;
        else if (!hb) r = -1;
        else r = strcmp(la, lb);
        if (r < 0) {
            if (!no1) puts(la);
            ha = rd(fa, la);
        } else if (r > 0) {
            if (!no2) { if (!no1) putchar('\t'); puts(lb); }
            hb = rd(fb, lb);
        } else {
            if (!no3) { if (!no1) putchar('\t'); if (!no2) putchar('\t'); puts(la); }
            ha = rd(fa, la);
            hb = rd(fb, lb);
        }
    }
    fclose(fa);
    fclose(fb);
    return 0;
}
