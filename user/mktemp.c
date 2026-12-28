/* user/mktemp.c - mktemp [TEMPLATE]: make an empty file; the X's at the end of TEMPLATE (default tmXXXXXX) become letters */
#include "stdio.h"
#include "string.h"

extern unsigned int getticks(void) __sdcccall(0);

static char name[64];

int main(int argc, char **argv)
{
    unsigned r;
    int n, i, try;
    FILE *f;

    r = getticks();
    for (try = 0; try < 20; try++) {
        strcpy(name, (argc > 0 && strlen(argv[0]) < 64) ? argv[0] : "tmXXXXXX");
        n = strlen(name);
        i = n;
        while (i > 0 && name[i - 1] == 'X') {
            i--;
            r = (r * 25173 + 13849) & 65535;
            name[i] = (char)('a' + ((r >> 8) & 15));
        }
        if (n - i < 3) { puts("mktemp: TEMPLATE needs 3 X's at its end"); return 1; }
        f = fopen(name, "r");
        if (f != 0) { fclose(f); continue; }
        f = fopen(name, "w");
        if (f == 0) break;
        fclose(f);
        puts(name);
        return 0;
    }
    puts("mktemp: cannot create a file");
    return 1;
}
