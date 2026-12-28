/* user/split.c - split [-l LINES | -b BYTES[k]] [FILE [PREFIX]]: PREFIXaa, PREFIXab, ...   (8.3 names: PREFIX <= 6) */
#include "stdio.h"
#include "string.h"
#define CU_NUM
#include "cu.h"

static char name[64];

int main(int argc, char **argv)
{
    int i = 0;
    int bopt = 0;
    int c, n;
    unsigned lim = 1000;
    unsigned cnt = 0;
    char *a;
    FILE *fo = 0;

    if (i < argc && argv[i][0] == '-' && (argv[i][1] == 'l' || argv[i][1] == 'b')) {
        bopt = (argv[i][1] == 'b');
        a = argv[i] + 2;
        if (*a == 0) { i++; a = (i < argc) ? argv[i] : a; }
        lim = cu_num(a);
        while (*a >= '0' && *a <= '9') a++;
        if (*a == 'k' || *a == 'K') lim = lim << 10;
        i++;
    }
    if (lim == 0) { puts("usage: split [-l LINES | -b BYTES[k]] [FILE [PREFIX]]"); return 1; }
    if (cu_open("split", (i < argc) ? argv[i] : 0) != 0) return 1;
    name[0] = 'x';
    name[1] = 0;
    if (i + 1 < argc && strlen(argv[i + 1]) < 60) strcpy(name, argv[i + 1]);
    n = strlen(name);
    name[n] = 'a';
    name[n + 1] = 'a';
    name[n + 2] = 0;
    for (;;) {
        c = cu_getc();
        if (c == EOF) break;
        if (fo == 0) {
            fo = fopen(name, "w");
            if (fo == 0) { prs("split: cannot create "); puts(name); cu_close(); return 1; }
            cnt = 0;
        }
        fputc(c, fo);
        if (bopt || c == '\n') cnt++;
        if (cnt >= lim) {
            fclose(fo);
            fo = 0;
            if (name[n + 1] == 'z') { name[n + 1] = 'a'; name[n]++; } else name[n + 1]++;
        }
    }
    if (fo != 0) fclose(fo);
    cu_close();
    return 0;
}
