/* user/stat.c - stat FILE...: name, type, size and 512-byte blocks (all the kernel tells; there are no modes or owners) */
#include "stdio.h"
#include "cuf.h"

int main(int argc, char **argv)
{
    int i;
    int rc = 0;
    u32 sz;
    FILE *f;

    if (argc < 1) { puts("usage: stat FILE..."); return 1; }
    for (i = 0; i < argc; i++) {
        if (opendir(argv[i]) == 0) {
            closedir();
            prs("  File: ");
            puts(argv[i]);
            puts("  Type: directory");
            continue;
        }
        f = fopen(argv[i], "r");
        if (f == 0) { prs("stat: cannot stat "); puts(argv[i]); rc = 1; continue; }
        fseek(f, 0L, SEEK_END);
        sz = (u32)ftell(f);
        fclose(f);
        prs("  File: ");
        puts(argv[i]);
        prs("  Type: regular file\n  Size: ");
        prnuml(sz);
        prs("  Blocks: ");
        prnuml((sz + 511UL) >> 9);
        putchar('\n');
    }
    return rc;
}
