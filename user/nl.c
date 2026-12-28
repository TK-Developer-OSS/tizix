/* user/nl.c - nl [-ba] [FILE...]: number the lines (blank ones only with -ba) */
#include "stdio.h"
#include "cu.h"

static unsigned ln;
static int all;

static void body(void)
{
    int c;
    int bol = 1;
    unsigned v;

    for (;;) {
        c = cu_getc();
        if (c == EOF) break;
        if (bol) {
            if (c != '\n' || all) {
                ln++;
                for (v = 10000; v > ln && v > 1; v = v / 10) putchar(' ');
                putchar(' ');
                prnum(ln);
                putchar('\t');
            } else prs("       ");
            bol = 0;
        }
        putchar(c);
        if (c == '\n') bol = 1;
    }
    if (!bol) putchar('\n');
}

int main(int argc, char **argv)
{
    int i = 0;
    int rc = 0;

    if (i < argc && argv[i][0] == '-' && argv[i][1] == 'b') { all = (argv[i][2] == 'a'); i++; }
    if (i >= argc) { body(); return 0; }
    for (; i < argc; i++) {
        if (cu_open("nl", argv[i]) != 0) { rc = 1; continue; }
        body();
        cu_close();
    }
    return rc;
}
