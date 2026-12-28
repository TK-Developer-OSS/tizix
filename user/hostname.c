/* user/hostname.c - hostname [NAME]: show or set the name of this machine (kept in /etc/hostname; "tizix" without the file) */
#include "stdio.h"

int main(int argc, char **argv)
{
    FILE *f;
    int c, n;

    if (argc > 0 && argv[0]) {
        f = fopen("/etc/hostname", "w");
        if (f == 0) { puts("hostname: cannot write /etc/hostname"); return 1; }
        fputs(argv[0], f);
        fputc('\n', f);
        fclose(f);
        return 0;
    }
    n = 0;
    f = fopen("/etc/hostname", "r");
    if (f != 0) {
        for (;;) {
            c = fgetc(f);
            if (c == EOF || c == '\n' || c == '\r') break;
            putchar(c);
            n++;
        }
        fclose(f);
    }
    if (n == 0) prs("tizix");
    putchar('\n');
    return 0;
}
