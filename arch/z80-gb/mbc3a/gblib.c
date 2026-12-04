/* gblib.c - the few C library functions the kernel uses, for --sdcccall 0. The ones in SDCC's sm83.lib are built
 *   with the default convention (arguments in registers) and copy to the wrong place when called with the arguments
 *   on the stack (the z80 ports have the same problem with div/mul, src/ivthelpers.c).
 *   memcpy is also reached as __memcpy (what SDCC's string.h turns memcpy into). */
void *__memcpy(void *d, const void *s, unsigned n)
{
    unsigned char *dp = d;
    const unsigned char *sp = s;
    while (n--)
        *dp++ = *sp++;
    return d;
}

void *memcpy(void *d, const void *s, unsigned n)
{
    return __memcpy(d, s, n);
}

void *memset(void *s, int c, unsigned n)
{
    unsigned char *p = s;
    while (n--)
        *p++ = (unsigned char)c;
    return s;
}

char *strchr(const char *s, int c)
{
    for (;; s++) {
        if (*s == (char)c)
            return (char *)s;
        if (!*s)
            return 0;
    }
}
