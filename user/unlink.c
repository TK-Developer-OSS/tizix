/* user/unlink.c - unlink FILE */
#include "stdio.h"

int main(int argc, char **argv)
{
    if (argc != 1) { puts("usage: unlink FILE"); return 1; }
    if (unlink(argv[0]) != 0) {
        prs("unlink: cannot unlink ");
        puts(argv[0]);
        return 1;
    }
    return 0;
}
