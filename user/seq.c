/* user/seq.c - seq [-s SEP] [FIRST [STEP]] LAST: whole numbers, -32768..32767 */
#include "stdio.h"

static int num(char *s)
{
    int neg = 0;
    int num_v = 0;
    if (*s == '-') { neg = 1; s++; }
    while (*s >= '0' && *s <= '9') { num_v = num_v * 10 + (*s - '0'); s++; }
    if (neg) return 0 - num_v;
    return num_v;
}

static void pr(int v)
{
    if (v < 0) { putchar('-'); prnum((unsigned)(0 - v)); return; }
    prnum((unsigned)v);
}

/* a > b with a sign (tzcc compares without one) */
static int gt(int gt_a, int gt_b)
{
    if ((gt_a < 0) != (gt_b < 0)) return gt_b < 0;
    return gt_a > gt_b;
}

int main(int argc, char **argv)
{
    char *sep = 0;
    int first = 1;
    int step = 1;
    int last, i, old, n;

    i = 0;
    if (argc > 1 && argv[0][0] == '-' && argv[0][1] == 's') { sep = argv[1]; i = 2; }
    n = argc - i;
    if (n < 1 || n > 3) { puts("usage: seq [-s SEP] [FIRST [STEP]] LAST"); return 1; }
    if (n > 1) first = num(argv[i]);
    if (n > 2) step = num(argv[i + 1]);
    last = num(argv[argc - 1]);
    if (step == 0) { puts("seq: STEP is 0"); return 1; }
    n = 0;
    for (;;) {
        if (step > 0 && gt(first, last)) break;
        if (step < 0 && gt(last, first)) break;
        if (n) { if (sep) prs(sep); else putchar('\n'); }
        n = 1;
        pr(first);
        old = first;
        first = first + step;
        if (step > 0 && gt(old, first)) break;     /* 16-bit wrap */
        if (step < 0 && gt(first, old)) break;
    }
    if (n) putchar('\n');
    return 0;
}
