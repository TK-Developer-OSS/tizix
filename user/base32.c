/* user/base32.c - base32 [-d] [FILE] */
#include "stdio.h"
#include "cu.h"

static int col;

static void out(int out_c)
{
    putchar(out_c);
    col++;
    if (col >= 76) { putchar('\n'); col = 0; }
}

static void digit(int v)
{
    out((v < 26) ? 'A' + v : '2' + v - 26);
}

int main(int argc, char **argv)
{
    int i = 0;
    int dopt = 0;
    int c;
    int bits = 0;
    int n = 0;
    unsigned acc = 0;

    if (i < argc && argv[i][0] == '-' && argv[i][1]) {
        if (argv[i][1] != 'd') { puts("usage: base32 [-d] [FILE]"); return 1; }
        dopt = 1;
        i++;
    }
    if (cu_open("base32", (i < argc) ? argv[i] : 0) != 0) return 1;
    for (;;) {
        c = cu_getc();
        if (c == EOF) break;
        if (dopt) {
            if (c == '=') break;
            if (c >= 'A' && c <= 'Z') c = c - 'A';
            else if (c >= '2' && c <= '7') c = c - '2' + 26;
            else continue;
            acc = ((acc << 5) | (unsigned)c) & 4095;
            bits = bits + 5;
            if (bits >= 8) { bits = bits - 8; putchar((int)((acc >> bits) & 255)); }
            continue;
        }
        acc = ((acc & 15) << 8) | (unsigned)(c & 255);
        bits = bits + 8;
        while (bits >= 5) { bits = bits - 5; digit((int)((acc >> bits) & 31)); n = (n + 1) & 7; }
    }
    if (!dopt) {
        if (bits > 0) { digit((int)((acc << (5 - bits)) & 31)); n = (n + 1) & 7; }
        while (n != 0) { out('='); n = (n + 1) & 7; }
        if (col > 0) putchar('\n');
    }
    cu_close();
    return 0;
}
