/* user/dirname.c - dirname PATH */
#include "stdio.h"
#include "string.h"

int main(int argc, char **argv)
{
    char *s;
    int n;

    if (argc < 1) { puts("usage: dirname PATH"); return 1; }
    s = argv[0];
    n = strlen(s);
    while (n > 1 && s[n - 1] == '/') n--;       /* trailing slashes */
    while (n > 0 && s[n - 1] != '/') n--;       /* the last name */
    while (n > 1 && s[n - 1] == '/') n--;       /* the slashes before it */
    if (n == 0) { puts("."); return 0; }
    s[n] = 0;
    puts(s);
    return 0;
}
