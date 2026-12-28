/* user/expr.c - expr ARG...: | & < <= = != >= > + - * / % ( ), 16-bit whole numbers or strings.
 *   Two stacks instead of a recursive parser: tzcc keeps local variables in fixed places.
 *   The shell expands nothing and keeps < > | & for itself, so those have words too: lt le gt ge or and. */
#include "stdio.h"
#include "string.h"

#define DEEP 16
static char *vs[DEEP];                  /* a value: its text, or 0 = the number in vn */
static int vn[DEEP];
static char os[DEEP];
static int nv, no, bad;

static int isnum(char *isn_s)
{
    if (*isn_s == '-') isn_s++;
    if (*isn_s == 0) return 0;
    while (*isn_s) { if (*isn_s < '0' || *isn_s > '9') return 0; isn_s++; }
    return 1;
}

static int num(char *num_s)
{
    int neg = 0;
    int v = 0;
    if (*num_s == '-') { neg = 1; num_s++; }
    while (*num_s) { v = v * 10 + (*num_s - '0'); num_s++; }
    return neg ? 0 - v : v;
}

/* operator codes: | & l(<) L(<=) = n(!=) G(>=) g(>) + - * / % ( ) */
static int code(char *s)
{
    int cod_c = s[0];
    if (cod_c == 0) return 0;
    if (s[1] == 0) {
        if (cod_c == '<') return 'l';
        if (cod_c == '>') return 'g';
        if (cod_c == '|' || cod_c == '&' || cod_c == '=' || cod_c == '+' || cod_c == '-' || cod_c == '*' || cod_c == '/' || cod_c == '%' || cod_c == '(' || cod_c == ')')
            return cod_c;
        return 0;
    }
    if (strcmp(s, "!=") == 0) return 'n';
    if (strcmp(s, "==") == 0) return '=';
    if (strcmp(s, "<=") == 0 || strcmp(s, "le") == 0) return 'L';
    if (strcmp(s, ">=") == 0 || strcmp(s, "ge") == 0) return 'G';
    if (strcmp(s, "lt") == 0) return 'l';
    if (strcmp(s, "gt") == 0) return 'g';
    if (strcmp(s, "or") == 0) return '|';
    if (strcmp(s, "and") == 0) return '&';
    return 0;
}

static int prec(int pre_c)
{
    if (pre_c == '|') return 1;
    if (pre_c == '&') return 2;
    if (pre_c == '+' || pre_c == '-') return 4;
    if (pre_c == '*' || pre_c == '/' || pre_c == '%') return 5;
    if (pre_c == '(') return 0;
    return 3;
}

static int zero(int k)
{
    if (vs[k] == 0) return vn[k] == 0;
    return vs[k][0] == 0;
}

static void apply(void)
{
    int o, a, b, r, x, y;

    no--;
    o = os[no];
    if (nv < 2) { bad = 1; return; }
    b = nv - 1;
    a = nv - 2;
    nv--;
    if (o == '|') { if (zero(a)) { vs[a] = vs[b]; vn[a] = vn[b]; } return; }
    if (o == '&') { if (zero(a) || zero(b)) { vs[a] = 0; vn[a] = 0; } return; }
    x = vn[a];
    y = vn[b];
    if (prec(o) == 3) {
        if (vs[a] == 0 && vs[b] == 0) {
            if ((x < 0) != (y < 0)) r = (x < 0) ? -1 : 1;       /* tzcc compares without a sign */
            else r = (x < y) ? -1 : ((x > y) ? 1 : 0);
        }
        else if (vs[a] == 0 || vs[b] == 0) r = 1;
        else r = strcmp(vs[a], vs[b]);
        if (o == '=') r = (r == 0);
        else if (o == 'n') r = (r != 0);
        else if (o == 'l') r = (r < 0);
        else if (o == 'L') r = (r <= 0);
        else if (o == 'g') r = (r > 0);
        else r = (r >= 0);
    } else {
        if (vs[a] != 0 || vs[b] != 0) { bad = 2; return; }
        if ((o == '/' || o == '%') && y == 0) { bad = 3; return; }
        r = 0;
        if (o == '+') r = x + y;
        else if (o == '-') r = x - y;
        else if (o == '*') r = x * y;
        else {
            unsigned ux = (unsigned)((x < 0) ? 0 - x : x);
            unsigned uy = (unsigned)((y < 0) ? 0 - y : y);
            if (o == '/') { r = (int)(ux / uy); if ((x < 0) != (y < 0)) r = 0 - r; }
            else { r = (int)(ux - (ux / uy) * uy); if (x < 0) r = 0 - r; }
        }
    }
    vs[a] = 0;
    vn[a] = r;
}

int main(int argc, char **argv)
{
    int i, c;
    int want = 1;                       /* 1 = a value comes next */

    if (argc < 1) { puts("usage: expr ARG..."); return 2; }
    for (i = 0; i < argc && !bad; i++) {
        c = code(argv[i]);
        if (nv >= DEEP - 1 || no >= DEEP - 1) { bad = 1; break; }
        if (want) {
            if (c == '(') { os[no] = '('; no++; continue; }
            if (isnum(argv[i])) { vs[nv] = 0; vn[nv] = num(argv[i]); }
            else vs[nv] = argv[i];
            nv++;
            want = 0;
            continue;
        }
        if (c == 0 || c == '(') { bad = 1; break; }
        if (c == ')') {
            while (no > 0 && os[no - 1] != '(' && !bad) apply();
            if (no == 0) { bad = 1; break; }
            no--;
            continue;
        }
        while (no > 0 && prec(os[no - 1]) >= prec(c) && !bad) apply();
        os[no] = (char)c;
        no++;
        want = 1;
    }
    while (no > 0 && !bad) { if (os[no - 1] == '(') bad = 1; else apply(); }
    if (bad == 2) { puts("expr: not a number"); return 2; }
    if (bad == 3) { puts("expr: division by zero"); return 2; }
    if (bad || nv != 1 || want) { puts("expr: syntax error"); return 2; }
    if (vs[0] != 0) puts(vs[0]);
    else {
        if (vn[0] < 0) { putchar('-'); prnum((unsigned)(0 - vn[0])); }
        else prnum((unsigned)vn[0]);
        putchar('\n');
    }
    return zero(0);
}
