/* user/paste.c - paste [-s] [-d C] FILE [FILE...]: at most 4 files side by side ("-" = stdin) */
#include "stdio.h"

#define FMAX 4
static FILE *fv[FMAX];
static char st[FMAX];                   /* 1 = stdin, 2 = at its end */

static int get(int get_k)
{
    int get_c;
    if (st[get_k] == 2) return EOF;
    if (st[get_k] == 1) { get_c = getchar(); if (get_c == 0x04) get_c = EOF; }
    else get_c = fgetc(fv[get_k]);
    if (get_c == EOF) st[get_k] = 2;
    return get_c;
}

int main(int argc, char **argv)
{
    int i = 0;
    int n = 0;
    int delim = '\t';
    int sopt = 0;
    int k, c, live, any;

    while (i < argc && argv[i][0] == '-' && argv[i][1]) {
        if (argv[i][1] == 's') sopt = 1;
        else if (argv[i][1] == 'd') {
            if (argv[i][2]) delim = argv[i][2];
            else { i++; if (i < argc) delim = argv[i][0]; }
        }
        i++;
    }
    if (i >= argc || argc - i > FMAX) { puts("usage: paste [-s] [-d C] FILE... (1 to 4 files)"); return 1; }
    for (k = 0; k < FMAX; k++) { fv[k] = 0; st[k] = 0; }        /* tzcc does not clear an array */
    for (; i < argc; i++) {
        if (argv[i][0] == '-' && argv[i][1] == 0) st[n] = 1;
        else {
            fv[n] = fopen(argv[i], "r");
            if (fv[n] == 0) { prs("paste: cannot open "); puts(argv[i]); return 1; }
        }
        n++;
    }
    if (sopt) {
        for (k = 0; k < n; k++) {
            any = 0;
            for (;;) {
                c = get(k);
                if (c == EOF) break;
                if (any == 2) { putchar(delim); any = 1; }
                if (c == '\n') any = 2; else { putchar(c); any = 1; }
            }
            putchar('\n');
        }
        return 0;
    }
    for (;;) {
        live = 0;
        for (k = 0; k < n; k++) {
            c = get(k);
            if (c != EOF && !live) {            /* the first file that still has a line: its delimiters are due */
                live = 1;
                for (any = 0; any < k; any++) putchar(delim);
            } else if (live && k > 0) putchar(delim);
            while (c != EOF && c != '\n') { putchar(c); c = get(k); }
        }
        if (!live) break;
        putchar('\n');
    }
    for (k = 0; k < n; k++) if (fv[k] != 0) fclose(fv[k]);
    return 0;
}
