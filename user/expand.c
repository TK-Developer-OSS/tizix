/* user/expand.c - expand [-t N] [FILE...]: tabs to spaces */
#include "stdio.h"
#define CU_NUM
#include "cu.h"

static int tab;

static void body(void)
{
    int c;
    int col = 0;

    for (;;) {
        c = cu_getc();
        if (c == EOF) break;
        if (c == '\t') {
            for (;;) {
                putchar(' ');
                col++;
                if (col >= tab) break;
            }
            col = 0;
            continue;
        }
        putchar(c);
        col++;
        if (c == '\n' || col >= tab) col = 0;
    }
}

int main(int argc, char **argv)
{
    int i = 0;
    int rc = 0;

    tab = 8;
    if (i < argc && argv[i][0] == '-' && argv[i][1] == 't') {
        if (argv[i][2]) tab = (int)cu_num(argv[i] + 2);
        else { i++; if (i < argc) tab = (int)cu_num(argv[i]); }
        i++;
    }
    if (tab < 1) { puts("usage: expand [-t N] [FILE...]"); return 1; }
    if (i >= argc) { body(); return 0; }
    for (; i < argc; i++) {
        if (cu_open("expand", argv[i]) != 0) { rc = 1; continue; }
        body();
        cu_close();
    }
    return rc;
}
