// tests/ok_ptr0.c - `p = 0;` on a pointer variable (tzcc for the Z80 used to drop the statement), and "\\t" in a string
// EXPECT: YYY
// EXPECT: [\t]
int putchar(int c);
static char nm[4];
static char *gp;
static void outs(char *outs_s) { while (*outs_s) { putchar(*outs_s); outs_s++; } }
int main() {
    char *p;
    p = nm;
    p = 0;
    putchar(p == 0 ? 'Y' : 'N');
    gp = nm;
    if (gp != 0) gp = 0;
    putchar(gp == 0 ? 'Y' : 'N');
    p = nm;
    p = 0;
    if (p) putchar('N'); else putchar('Y');
    putchar(10);
    outs("[\\t]");
    putchar(10);
    return 0;
}
