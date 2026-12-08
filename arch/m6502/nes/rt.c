/* rt.c - the rest of the commands' runtime (tzcc/include/tizix.h) on the NES, in the ROM and shared by all
 * commands: prs / prnum / prnuml, the absolute memory helpers, ctype, and the string functions user/string.c
 * lacks. They work on the command's memory (its bank is mapped) and print through the DRIVER's drv_putc.
 * A command runs in one 8KB bank at 0x6000 (getbase) and has no extra blocks; overlays (callovl) are not
 * supported. As arch/z80-gb/mbc3a/user/gbrt.c. */
#include "../../../user/string.h"
extern int drv_putc(int c);
#define putchar drv_putc
void prs(char *s)
{
    while (*s)
        putchar(*s++);
}

/* by subtraction: no 32-bit division (the kernel exports __divulong but not __modulong) */
static const unsigned long pow10[] = { 1000000000UL, 100000000UL, 10000000UL, 1000000UL, 100000UL,
                                       10000UL, 1000UL, 100UL, 10UL, 1UL };
void prnuml(unsigned long v)
{
    unsigned char i, d, lead = 1;
    for (i = 0; i < 10; i++) {
        d = 0;
        while (v >= pow10[i]) { v -= pow10[i]; d++; }
        if (d || !lead || i == 9) {
            putchar('0' + d);
            lead = 0;
        }
    }
}

void prnum(unsigned n)
{
    prnuml(n);
}

unsigned getbase(void) { return 0x6000; }
unsigned char peek(unsigned addr) { return *(volatile unsigned char *)addr; }
void poke(unsigned addr, unsigned char v) { *(volatile unsigned char *)addr = v; }
unsigned peekw(unsigned addr) { return *(volatile unsigned *)addr; }
void pokew(unsigned addr, unsigned v) { *(volatile unsigned *)addr = v; }

void absmove(unsigned dst, unsigned src, unsigned n)
{
    unsigned char *d = (unsigned char *)dst, *s = (unsigned char *)src;
    while (n--)
        *d++ = *s++;
}

void absmovd(unsigned dst, unsigned src, unsigned n)
{
    unsigned char *d = (unsigned char *)dst + n, *s = (unsigned char *)src + n;
    while (n--)
        *--d = *--s;
}

unsigned absscan(unsigned p, unsigned ch, unsigned n)
{
    while (n && *(unsigned char *)p != (unsigned char)ch) { p++; n--; }
    return p;
}

unsigned absrscan(unsigned p, unsigned ch, unsigned n)
{
    while (n && *(unsigned char *)(p - 1) != (unsigned char)ch) { p--; n--; }
    return p;
}

unsigned callovl(unsigned addr, unsigned arg) { (void)addr; (void)arg; return 0; }
/* A command's extra memory (vi's text): on the NES it is what is left of its own bank, from the end of its
 * statics (the header at 0x10, crt0cmd.s) to argv[] (the header at 0x12, src/kexec.c). Called with the command's
 * bank mapped. */
unsigned getxbase(void) { return *(unsigned *)0x6010; }
unsigned getxsize(void) { return *(unsigned *)0x6012 - *(unsigned *)0x6010; }

void *memmove(void *dst, const void *src, size_t n)
{
    if ((unsigned)dst > (unsigned)src)
        absmovd((unsigned)dst, (unsigned)src, n);
    else
        absmove((unsigned)dst, (unsigned)src, n);
    return dst;
}

void *memchr(const void *s, int c, size_t n)
{
    const unsigned char *p = s;
    for (; n; n--, p++)
        if (*p == (unsigned char)c)
            return (void *)p;
    return 0;
}

char *strncat(char *dst, const char *src, size_t n)
{
    char *d = dst;
    while (*d)
        d++;
    while (n-- && *src)
        *d++ = *src++;
    *d = 0;
    return dst;
}

int isdigit(int c) { return c >= '0' && c <= '9'; }
int isupper(int c) { return c >= 'A' && c <= 'Z'; }
int islower(int c) { return c >= 'a' && c <= 'z'; }
int isalpha(int c) { return isupper(c) || islower(c); }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int isspace(int c) { return c == ' ' || (c >= 9 && c <= 13); }
int isxdigit(int c) { return isdigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
int isprint(int c) { return c >= 0x20 && c < 0x7F; }
int isgraph(int c) { return c > 0x20 && c < 0x7F; }
int iscntrl(int c) { return (c >= 0 && c < 0x20) || c == 0x7F; }
int ispunct(int c) { return isgraph(c) && !isalnum(c); }
int toupper(int c) { return islower(c) ? c - 0x20 : c; }
int tolower(int c) { return isupper(c) ? c + 0x20 : c; }
