/* user/fold.c - fold [-s] [-w WIDTH] [FILE...] */
#include "stdio.h"
#define CU_NUM
#include "cu.h"

#define LMAX 256
static char line[LMAX];
static int width, sopt;

/* the column after character c printed at column col */
static int adv(int adv_col, int adv_c)
{
    if (adv_c == '\t') return (adv_col | 7) + 1;
    return adv_col + 1;
}

static void body(void)
{
    int c, bod_i, k;
    int n = 0;
    int col = 0;

    for (;;) {
        c = cu_getc();
        if (c == EOF) break;
        if (c == '\n') {
            for (bod_i = 0; bod_i < n; bod_i++) putchar(line[bod_i]);
            putchar('\n');
            n = 0;
            col = 0;
            continue;
        }
        if (n > 0 && (adv(col, c) > width || n >= LMAX - 1)) {
            k = n;
            if (sopt) {
                while (k > 0 && line[k - 1] != ' ') k--;
                if (k == 0) k = n;
            }
            for (bod_i = 0; bod_i < k; bod_i++) putchar(line[bod_i]);
            putchar('\n');
            for (bod_i = k; bod_i < n; bod_i++) line[bod_i - k] = line[bod_i];
            n = n - k;
            col = 0;
            for (bod_i = 0; bod_i < n; bod_i++) col = adv(col, line[bod_i]);
        }
        line[n] = (char)c;
        n++;
        col = adv(col, c);
    }
    for (bod_i = 0; bod_i < n; bod_i++) putchar(line[bod_i]);
}

int main(int argc, char **argv)
{
    int i = 0;
    int rc = 0;

    width = 80;
    while (i < argc && argv[i][0] == '-' && argv[i][1]) {
        if (argv[i][1] == 's') sopt = 1;
        else if (argv[i][1] == 'w') {
            if (argv[i][2]) width = (int)cu_num(argv[i] + 2);
            else { i++; if (i < argc) width = (int)cu_num(argv[i]); }
        } else width = (int)cu_num(argv[i] + 1);
        i++;
    }
    if (width < 1 || width >= LMAX) { puts("fold: WIDTH is 1 to 255"); return 1; }
    if (i >= argc) { body(); return 0; }
    for (; i < argc; i++) {
        if (cu_open("fold", argv[i]) != 0) { rc = 1; continue; }
        body();
        cu_close();
    }
    return rc;
}
