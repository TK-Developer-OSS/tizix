/* user/tac.c - tac [FILE...]: the lines in reverse */
#include "stdio.h"
#include "string.h"
#include "cu.h"
#include "linesel.h"

static int ls_same(char *ls__a, char *ls__b) { (void)ls__a; (void)ls__b; return 0; }

static int before(char *a, unsigned na, char *b, unsigned nb)
{
    (void)a;
    (void)b;
    return na > nb;
}

int main(int argc, char **argv)
{
    int i;
    int rc = 0;

    if (argc < 1) return ls_run("tac", 0, 0);
    for (i = 0; i < argc; i++) if (ls_run("tac", argv[i], 0) != 0) rc = 1;
    return rc;
}
