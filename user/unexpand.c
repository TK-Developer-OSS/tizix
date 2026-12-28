/* user/unexpand.c - unexpand [-a] [-t N] [FILE...]: spaces to tabs (leading ones; every run with -a or -t) */
#include "stdio.h"
#define CU_NUM
#include "cu.h"

static int tab, all;

static void body(void)
{
    int c;
    int col = 0;                        /* column inside the tab stop */
    int sp = 0;                         /* spaces held back */
    int lead = 1;
    int one = 0;                        /* a lone space that ended at a tab stop: a tab if a blank follows */

    for (;;) {
        c = cu_getc();
        if (one) { putchar((c == ' ' || c == '\t') ? '\t' : ' '); one = 0; }
        if (c == ' ' && (lead || all)) {
            sp++;
            col++;
            if (col >= tab) {
                if (sp > 1) putchar('\t'); else one = 1;
                sp = 0;
                col = 0;
            }
            continue;
        }
        if (c == '\t') { putchar('\t'); sp = 0; col = 0; continue; }
        while (sp > 0) { putchar(' '); sp--; }
        if (c == EOF) break;
        putchar(c);
        lead = 0;
        col++;
        if (col >= tab) col = 0;
        if (c == '\n') { col = 0; lead = 1; }
    }
}

int main(int argc, char **argv)
{
    int i = 0;
    int rc = 0;

    tab = 8;
    while (i < argc && argv[i][0] == '-' && argv[i][1]) {
        all = 1;
        if (argv[i][1] == 't') {
            if (argv[i][2]) tab = (int)cu_num(argv[i] + 2);
            else { i++; if (i < argc) tab = (int)cu_num(argv[i]); }
        }
        i++;
    }
    if (tab < 1) { puts("usage: unexpand [-a] [-t N] [FILE...]"); return 1; }
    if (i >= argc) { body(); return 0; }
    for (; i < argc; i++) {
        if (cu_open("unexpand", argv[i]) != 0) { rc = 1; continue; }
        body();
        cu_close();
    }
    return rc;
}
