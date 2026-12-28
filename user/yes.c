/* user/yes.c - yes [STRING...]: repeat until Ctrl+C / kill */
#include "stdio.h"

int main(int argc, char **argv)
{
    int i;

    for (;;) {
        if (argc < 1) { puts("y"); continue; }
        for (i = 0; i < argc; i++) {
            if (i > 0) putchar(' ');
            prs(argv[i]);
        }
        putchar('\n');
    }
    return 0;
}
