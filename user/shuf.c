/* user/shuf.c - shuf [-n COUNT] [FILE]: the lines in a random order.
 *   The order is a mix of the line number and the clock ticks at the start, so every pass sees the same one. */
#include "stdio.h"
#include "string.h"
#define CU_NUM
#include "cu.h"
#include "linesel.h"

extern unsigned int getticks(void) __sdcccall(0);

static unsigned seed;

static int ls_same(char *ls__a, char *ls__b) { (void)ls__a; (void)ls__b; return 0; }

static unsigned mix(unsigned n)
{
    int mix_i;
    n = (n ^ seed) & 65535;
    for (mix_i = 0; mix_i < 3; mix_i++) {
        n = (n * 25173 + 13849) & 65535;
        n = n ^ (n >> 7);
    }
    return n;
}

static int before(char *a, unsigned na, char *b, unsigned nb)
{
    unsigned x = mix(na);
    unsigned y = mix(nb);
    (void)a;
    (void)b;
    if (x != y) return x < y;
    return na < nb;
}

int main(int argc, char **argv)
{
    unsigned cnt = 0;
    int i = 0;

    if (argc > 1 && argv[0][0] == '-' && argv[0][1] == 'n') {
        cnt = cu_num(argv[1]);
        i = 2;
        if (cnt == 0) return 0;
    }
    seed = getticks();
    return ls_run("shuf", (i < argc) ? argv[i] : 0, cnt);
}
