/* user/cuf.h - like cu.h, for the CORE commands that need 32-bit arithmetic.
 *   tzcc has only + - and compare for a long, so on the Z80 SDCC compiles these (PKG_SDCC in arch/packages.mk).
 *   Such a command keeps its variables in main() and passes pointers: iy_reg does not relocate a static scalar, nor a
 *   string literal that is assigned to a pointer. */
#ifndef CUF_H
#define CUF_H

#ifdef TZ_SYSCALL
#define u32 unsigned int                /* the 32-bit machines */
#else
#define u32 unsigned long
#endif

/* *n = *n / d, and the remainder.  No library: a call to z80.lib would not be relocated. */
static unsigned cuf_div(u32 *n, unsigned d)
{
    u32 v = *n;
    u32 r = 0;
    unsigned char i;
    for (i = 0; i < 32; i++) {
        r = r << 1;
        if (v & 0x80000000UL) r |= 1;
        v = v << 1;
        if (r >= d) { r -= d; v |= 1; }
    }
    *n = v;
    return (unsigned)r;
}

#ifdef __SDCC
static void prs(const char *s)
{
    while (*s) putchar(*s++);
}

static void prnuml(u32 v)
{
    char d[10];
    unsigned char n = 0;
    do { d[n++] = (char)('0' + cuf_div(&v, 10)); } while (v != 0);
    while (n) putchar(d[--n]);
}
#define prnum(v) prnuml((u32)(v))
#endif

/* f = 0: stdin */
static int cuf_getc(FILE *f)
{
    int c;
    if (f != 0) return fgetc(f);
    c = getchar();
    if (c == 0x04) return EOF;          /* Ctrl+D; the same rule as cat */
    return c;
}

/* 0 = ok; *f stays 0 for "-" (stdin).  1 = cannot open (the message is out). */
static int cuf_open(const char *cmd, const char *path, FILE **f)
{
    *f = 0;
    if (path[0] == '-' && path[1] == 0) return 0;
    *f = fopen(path, "r");
    if (*f != 0) return 0;
    prs(cmd);
    prs(": cannot open ");
    puts(path);
    return 1;
}
#endif
