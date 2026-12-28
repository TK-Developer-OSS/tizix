/* user/base64.c - base64 [-d] [-w COLS] [FILE] */
#include "stdio.h"
#define CU_NUM
#include "cu.h"

static char tb[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static int cols, col;

static void out(int out_c)
{
    putchar(out_c);
    col++;
    if (cols > 0 && col >= cols) { putchar('\n'); col = 0; }
}

static int val(int val_c)
{
    if (val_c >= 'A' && val_c <= 'Z') return val_c - 'A';
    if (val_c >= 'a' && val_c <= 'z') return val_c - 'a' + 26;
    if (val_c >= '0' && val_c <= '9') return val_c - '0' + 52;
    if (val_c == '+') return 62;
    if (val_c == '/') return 63;
    return -1;
}

int main(int argc, char **argv)
{
    int i = 0;
    int dopt = 0;
    int c, v;
    int k = 0;
    int acc = 0;

    cols = 76;
    while (i < argc && argv[i][0] == '-' && argv[i][1]) {
        if (argv[i][1] == 'd') dopt = 1;
        else if (argv[i][1] == 'w') {
            if (argv[i][2]) cols = (int)cu_num(argv[i] + 2);
            else { i++; if (i < argc) cols = (int)cu_num(argv[i]); }
        } else { puts("usage: base64 [-d] [-w COLS] [FILE]"); return 1; }
        i++;
    }
    if (cu_open("base64", (i < argc) ? argv[i] : 0) != 0) return 1;
    for (;;) {
        c = cu_getc();
        if (c == EOF) break;
        if (dopt) {
            if (c == '=') break;
            v = val(c);
            if (v < 0) continue;
            if (k > 0) putchar(((acc << (k * 2)) | (v >> (6 - k * 2))) & 255);
            acc = v;
            k = (k + 1) & 3;
            continue;
        }
        c = c & 255;
        if (k == 0) { out(tb[c >> 2]); acc = (c & 3) << 4; k = 1; }
        else if (k == 1) { out(tb[acc | (c >> 4)]); acc = (c & 15) << 2; k = 2; }
        else { out(tb[acc | (c >> 6)]); out(tb[c & 63]); k = 0; }
    }
    if (!dopt) {
        if (k > 0) {
            out(tb[acc]);
            if (k == 1) out('=');
            out('=');
        }
        if (col > 0) putchar('\n');
    }
    cu_close();
    return 0;
}
