/* user/cut.c - cut -c LIST | -f LIST [-d C] [-s] [FILE...]     LIST = 1,3-5,7- */
#include "stdio.h"
#include "cu.h"

#define LMAX 160
static char line[LMAX];
static char *list;
static int bychar, delim, only;

static int sel(unsigned sel_n)
{
    char *p = list;
    unsigned sel_a, b;

    while (*p) {
        sel_a = 0;
        while (*p >= '0' && *p <= '9') { sel_a = sel_a * 10 + (unsigned)(*p - '0'); p++; }
        b = sel_a;
        if (*p == '-') {
            p++;
            b = 0;
            while (*p >= '0' && *p <= '9') { b = b * 10 + (unsigned)(*p - '0'); p++; }
            if (b == 0) b = 65535;
        }
        if (sel_n >= sel_a && sel_n <= b && sel_n > 0) return 1;
        if (*p == 0) break;
        p++;
    }
    return 0;
}

static void put(void)
{
    unsigned put_n = 1;
    int put_i, has, out;

    if (bychar) {
        for (put_i = 0; line[put_i]; put_i++) if (sel((unsigned)(put_i + 1))) putchar(line[put_i]);
        putchar('\n');
        return;
    }
    has = 0;
    for (put_i = 0; line[put_i]; put_i++) if ((line[put_i] & 255) == delim) has = 1;
    if (!has) { if (!only) puts(line); return; }
    out = 0;
    put_i = 0;
    for (;;) {
        if (sel(put_n)) {
            if (out) putchar(delim);
            out = 1;
            while (line[put_i] && (line[put_i] & 255) != delim) { putchar(line[put_i]); put_i++; }
        } else {
            while (line[put_i] && (line[put_i] & 255) != delim) put_i++;
        }
        if (line[put_i] == 0) break;
        put_i++;
        put_n++;
    }
    putchar('\n');
}

static void body(void)
{
    int c;
    int n = 0;

    for (;;) {
        c = cu_getc();
        if (c == EOF) { if (n) { line[n] = 0; put(); } break; }
        if (c == '\n') { line[n] = 0; put(); n = 0; continue; }
        if (n < LMAX - 1) { line[n] = (char)c; n++; }
    }
}

int main(int argc, char **argv)
{
    int i = 0;
    int rc = 0;
    char *a;
    char o;

    delim = '\t';
    while (i < argc && argv[i][0] == '-' && argv[i][1]) {
        a = argv[i];
        o = a[1];
        if (o == 's') { only = 1; i++; continue; }
        a = a + 2;
        if (*a == 0) { i++; if (i >= argc) break; a = argv[i]; }
        if (o == 'd') delim = a[0] & 255;
        else if (o == 'c' || o == 'b') { list = a; bychar = 1; }
        else if (o == 'f') list = a;
        i++;
    }
    if (list == 0) { puts("usage: cut -c LIST | -f LIST [-d C] [-s] [FILE...]"); return 1; }
    if (i >= argc) { body(); return 0; }
    for (; i < argc; i++) {
        if (cu_open("cut", argv[i]) != 0) { rc = 1; continue; }
        body();
        cu_close();
    }
    return rc;
}
