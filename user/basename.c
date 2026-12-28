/* user/basename.c - basename PATH [SUFFIX] */
#include "stdio.h"
#include "string.h"

int main(int argc, char **argv)
{
    char *s;
    char *p;
    int n, m;

    if (argc < 1) { puts("usage: basename PATH [SUFFIX]"); return 1; }
    s = argv[0];
    n = strlen(s);
    while (n > 1 && s[n - 1] == '/') { n--; s[n] = 0; }
    if (n > 1) {
        p = strrchr(s, '/');
        if (p != 0) s = p + 1;
    }
    if (argc > 1) {
        n = strlen(s);
        m = strlen(argv[1]);
        if (n > m && strcmp(s + n - m, argv[1]) == 0) s[n - m] = 0;
    }
    puts(s);
    return 0;
}
