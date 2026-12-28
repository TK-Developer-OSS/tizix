/* user/tsort.c - tsort [FILE]: topological sort of "before after" pairs.  Up to 60 names / 120 pairs on the Z80. */
#include "stdio.h"
#include "string.h"
#include "cu.h"

#ifdef TZ_SYSCALL
#define NMAX 250
#define PMAX 600
#define TXT  6000
#else
#define NMAX 60
#define PMAX 120
#define TXT  600
#endif
static char txt[TXT];
static unsigned off[NMAX];
static char pa[PMAX];
static char pb[PMAX];
static char done[NMAX];
static char w[64];
static int nn, np, used;

static int word(void)
{
    int c;
    int k = 0;
    for (;;) {
        c = cu_getc();
        if (c == EOF) break;
        if (c == ' ' || c == '\t' || c == '\n') { if (k) break; continue; }
        if (k < 63) { w[k] = (char)c; k++; }
    }
    w[k] = 0;
    return k;
}

static int id(void)
{
    int id_i;
    for (id_i = 0; id_i < nn; id_i++) if (strcmp(txt + off[id_i], w) == 0) return id_i;
    id_i = strlen(w) + 1;
    if (nn >= NMAX || used + id_i > TXT) return -1;
    off[nn] = (unsigned)used;
    strcpy(txt + used, w);
    used = used + id_i;
    nn++;
    return nn - 1;
}

int main(int argc, char **argv)
{
    int a, b, i, j, left, hit;

    if (cu_open("tsort", (argc > 0) ? argv[0] : 0) != 0) return 1;
    for (;;) {
        if (word() == 0) break;
        a = id();
        if (word() == 0) { puts("tsort: odd number of names"); cu_close(); return 1; }
        b = id();
        if (a < 0 || b < 0 || np >= PMAX) { puts("tsort: too many names"); cu_close(); return 1; }
        if (a != b) { pa[np] = (char)a; pb[np] = (char)b; np++; }
    }
    cu_close();
    left = nn;
    for (i = 0; i < nn; i++) done[i] = 0;                       /* tzcc does not clear an array */
    while (left > 0) {
        hit = 0;
        for (i = 0; i < nn; i++) {
            if (done[i]) continue;
            for (j = 0; j < np; j++) if ((pb[j] & 255) == i && !done[pa[j] & 255]) break;
            if (j < np) continue;
            puts(txt + off[i]);
            done[i] = 1;
            left--;
            hit = 1;
        }
        if (!hit) { puts("tsort: the input has a loop"); return 1; }
    }
    return 0;
}
