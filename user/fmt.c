/* user/fmt.c - fmt [-w WIDTH] [FILE...]: refill paragraphs; a blank line ends one */
#include "stdio.h"
#define CU_NUM
#include "cu.h"

#define WMAX 128
static char word[WMAX];
static int width, col;

static void flushw(int flu_n)
{
    int flu_i;
    if (flu_n == 0) return;
    if (col > 0) {
        if (col + 1 + flu_n > width) { putchar('\n'); col = 0; }
        else { putchar(' '); col++; }
    }
    for (flu_i = 0; flu_i < flu_n; flu_i++) putchar(word[flu_i]);
    col = col + flu_n;
}

static void body(void)
{
    int c;
    int n = 0;
    int nls = 0;

    for (;;) {
        c = cu_getc();
        if (c == EOF) break;
        if (c == ' ' || c == '\t' || c == '\n') {
            flushw(n);
            n = 0;
            if (c == '\n') {
                nls++;
                if (nls > 1) {
                    if (col > 0) putchar('\n');
                    putchar('\n');
                    col = 0;
                }
            }
            continue;
        }
        nls = 0;
        if (n >= WMAX) { flushw(n); n = 0; }
        word[n] = (char)c;
        n++;
    }
    flushw(n);
    if (col > 0) putchar('\n');
    col = 0;
}

int main(int argc, char **argv)
{
    int i = 0;
    int rc = 0;

    width = 75;
    if (i < argc && argv[i][0] == '-' && argv[i][1]) {
        if (argv[i][1] != 'w') width = (int)cu_num(argv[i] + 1);
        else if (argv[i][2]) width = (int)cu_num(argv[i] + 2);
        else { i++; if (i < argc) width = (int)cu_num(argv[i]); }
        i++;
    }
    if (width < 1) { puts("usage: fmt [-w WIDTH] [FILE...]"); return 1; }
    if (i >= argc) { body(); return 0; }
    for (; i < argc; i++) {
        if (cu_open("fmt", argv[i]) != 0) { rc = 1; continue; }
        body();
        cu_close();
    }
    return rc;
}
