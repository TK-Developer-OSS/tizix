/* user/dnscli.h - DNS over TCP for dig, host and nslookup on the Z80 ports (net-tools and bind-utils, package NET).
 *   The network link of these ports carries TCP only, and name servers answer on TCP port 53 too (RFC 7766).
 *   The three commands are this one program with a different way of printing: DNS_DIG, DNS_HOST or DNS_NSLOOKUP is
 *   defined before the #include.  Start `net &` first.
 *   Name server: @SERVER (dig) or the last argument (host, nslookup), then "nameserver" in /etc/resolv.conf, then 8.8.8.8.
 *   The code and the stack share two blocks.  The stack needs about 780 bytes, more than half of it the reply, and an
 *   overflow silently writes over the end of the code, so user/Makefile limits the size (DNS_MAX).
 *   String literals only appear as arguments: iy_reg does not relocate one that is assigned to a pointer. */
#include "stdio.h"
#include "string.h"
#include "netcli.h"

extern unsigned int getticks(void);

#define BUFSZ   448                     /* the longest reply; the stack has 100 bytes to spare with this (measured) */
#define T_REPLY 1000                    /* 10 seconds for the whole reply */

#define T_A     1
#define T_NS    2
#define T_CNAME 5
#define T_SOA   6
#define T_PTR   12
#define T_MX    15
#define T_TXT   16
#define T_AAAA  28

static void outs(const char *s)
{
    while (*s)
        putchar(*s++);
}

static unsigned w16(const unsigned char *p)
{
    return ((unsigned)p[0] << 8) | (unsigned)p[1];
}

static void outu(unsigned v)
{
    printf("%u", v);
}

static void outx(unsigned v)            /* the DRIVER's printf has no %x */
{
    unsigned char s = 12, d, on = 0;

    for (;;) {
        d = (unsigned char)(v >> s) & 15;
        if (d || on || s == 0) { putchar(d < 10 ? '0' + d : 'a' + d - 10); on = 1; }
        if (s == 0) break;
        s -= 4;
    }
}

/* the record types: each name is followed by its number */
#define TYPES "A\1NS\2CNAME\5SOA\6PTR\14MX\17TXT\20AAAA\34"

static void outtype(const char *p, unsigned t)  /* p is TYPES: an argument is relocated */
{
    const char *b;

    do {
        b = p;
        while (*p >= ' ') p++;
        if ((unsigned)*p == t) {
            while (b < p) putchar(*b++);
            return;
        }
        p++;
    } while (*p);
    outs("TYPE");
    outu(t);
}

static unsigned typecode(const char *p, const char *s)
{
    const char *q;

    do {
        q = s;
        while (*p >= ' ') {
            if (q && (*q & 0xDF) == *p) q++;
            else q = 0;
            p++;
        }
        if (q && *q == 0) return (unsigned)*p;
        p++;
    } while (*p);
    return 0;
}

/* print the name at offset o (follows compression); returns the offset after it */
static unsigned outname(const unsigned char *m, unsigned len, unsigned o)
{
    unsigned end = 0, c;
    unsigned char hops = 0;

    for (;;) {
        if (o >= len) break;
        c = m[o];
        if ((c & 0xC0) == 0xC0) {
            if (end == 0) end = o + 2;
            o = ((c & 0x3F) << 8) | m[o + 1];
            if (++hops > 20) break;
            continue;
        }
        o++;
        if (c == 0) break;
        while (c > 0 && o < len) { putchar(m[o]); o++; c--; }
        putchar('.');
    }
    return end ? end : o;
}

static unsigned skipname(const unsigned char *m, unsigned len, unsigned o)
{
    unsigned c;

    while (o < len) {
        c = m[o];
        if ((c & 0xC0) == 0xC0) return o + 2;
        o += c + 1;
        if (c == 0) break;
    }
    return o;
}

static void rdata(const unsigned char *m, unsigned len, unsigned o, unsigned t, unsigned n)
{
    unsigned i;

    if (t == T_A && n == 4) {
        for (i = 0; i < 4; i++) { if (i) putchar('.'); outu(m[o + i]); }
    } else if (t == T_AAAA && n == 16) {
        for (i = 0; i < 16; i += 2) { if (i) putchar(':'); outx(w16(m + o + i)); }
    } else if (t == T_MX) {
        outu(w16(m + o));
        putchar(' ');
        outname(m, len, o + 2);
    } else if (t == T_TXT) {
        putchar('"');
        for (i = 1; i <= m[o] && i < n; i++) putchar(m[o + i]);
        putchar('"');
    } else if (t == T_NS || t == T_CNAME || t == T_PTR || t == T_SOA) {
        outname(m, len, o);
    } else {
        outu(n);
        outs(" bytes");
    }
}

static unsigned char isip(const char *s)
{
    unsigned char dots = 0;
    while (*s) {
        if (*s == '.') dots++;
        else if (*s < '0' || *s > '9') return 0;
        s++;
    }
    return dots == 3;
}

/* a.b.c.d -> d.c.b.a.in-addr.arpa */
static void revname(char *d, const char *s)
{
    const char *e = s + strlen(s);
    const char *b;
    const char *p;

    for (;;) {
        b = e;
        while (b > s && b[-1] != '.') b--;
        for (p = b; p < e; p++) *d++ = *p;
        *d++ = '.';
        if (b == s) break;
        e = b - 1;
    }
    *d = 0;
    strcat(d, "in-addr.arpa");
}

/* the first "nameserver" of /etc/resolv.conf into d (at most 32 characters); l is room for a line of 64 */
static void server(char *d, char *l)
{
    FILE *f;
    char *p;
    unsigned char i;

    strcpy(d, "8.8.8.8");
    f = fopen("/etc/resolv.conf", "r");
    if (f == 0) return;
    while (fgets(l, 64, f)) {
        if (strncmp(l, "nameserver", 10) != 0) continue;
        p = l + 10;
        while (*p == ' ' || *p == '\t') p++;
        for (i = 0; p[i] > ' ' && i < 32; i++) d[i] = p[i];
        d[i] = 0;
        break;
    }
    fclose(f);
}

static unsigned char rdn(unsigned char *d, unsigned n, unsigned t0)
{
    int g;
    while (n > 0) {
        g = net_read((char *)d, (int)n);
        if (g > 0) { d += g; n -= (unsigned)g; }
        else if ((unsigned)(getticks() - t0) > T_REPLY) return 0;
    }
    return 1;
}

/* ask; the reply is in m, its length is returned (0 = no reply, message out) */
static unsigned query(unsigned char *m, char *srv, const char *name, unsigned type)
{
    unsigned char *q;
    unsigned char *l;
    unsigned n, k, t0;
    unsigned char c;

    k = strlen(srv);
    if (strchr(srv, ':') == 0) strcat(srv, ":53");      /* taken off again after the connection */
    memset(m, 0, 14);
    t0 = getticks();
    m[2] = (unsigned char)(t0 >> 8);
    m[3] = (unsigned char)t0;
    m[4] = 1;                           /* recursion desired */
    m[7] = 1;                           /* one question */
    q = m + 14;
    while (*name) {
        l = q++;
        c = 0;
        while (*name && *name != '.') { *q++ = (unsigned char)*name++; c++; }
        if (c == 0 || c > 63) { outs("bad name\n"); return 0; }
        *l = c;
        if (*name == '.') name++;
    }
    *q++ = 0;
    *q++ = 0;
    *q++ = (unsigned char)type;
    *q++ = 0;
    *q++ = 1;                           /* class IN */
    n = (unsigned)(q - m);
    m[1] = (unsigned char)(n - 2);      /* a name is at most 64 characters here */

    c = (unsigned char)net_connect(srv);
    srv[k] = 0;
    if (c != 0) {
        outs(";; no connection (is `net &` running?)\n");
        return 0;
    }
    k = 0;
    while (k < n) {
        k += (unsigned)net_write((char *)m + k, (int)(n - k));
        if ((unsigned)(getticks() - t0) > T_REPLY) break;
    }
    t0 = getticks();
    n = 0;
    if (rdn(m, 2, t0)) {
        n = w16(m);
        k = n;
        if (n > BUFSZ) n = BUFSZ;
        if (!rdn(m, n, t0)) n = 0;
    }
    net_close();
    if (n < 12) {
        printf(";; no answer from %s\n", srv);
        return 0;
    }
    return n;
}

static int run(int argc, char **argv, unsigned char *m, char *srv, char *rev)
{
    const char *name = 0;
    unsigned type = 0, t, n, o, cnt, rc, len;
    unsigned char i, given = 0, shrt = 0, hit = 0;
    unsigned long ttl;
    char *a;

    server(srv, (char *)m);
    for (i = 0; i < (unsigned char)argc; i++) {
        a = argv[i];
#ifdef DNS_DIG
        if (a[0] == '@') { if (strlen(a) < 34) strcpy(srv, a + 1); continue; }
        if (strcmp(a, "+short") == 0) { shrt = 1; continue; }
        if (strcmp(a, "-x") == 0) continue;
        if (name && type == 0 && typecode(TYPES, a)) { type = typecode(TYPES, a); continue; }
        if (a[0] == '+') continue;
#else
        if (strcmp(a, "-t") == 0 && i + 1 < (unsigned char)argc) { i++; type = typecode(TYPES, argv[i]); continue; }
        if (strncmp(a, "-type=", 6) == 0) { type = typecode(TYPES, a + 6); continue; }
        if (name) { if (strlen(a) < 34) strcpy(srv, a); continue; }
#endif
        if (strlen(a) > 63) { outs("the name is too long\n"); return 1; }
        if (isip(a) && strlen(a) < 16) { revname(rev, a); name = rev; given = 1; }
        else name = a;
    }
    if (name == 0) {
#if defined(DNS_DIG)
        outs("usage: dig [@SERVER] NAME|ADDRESS [TYPE] [+short]\n");
#elif defined(DNS_HOST)
        outs("usage: host [-t TYPE] NAME|ADDRESS [SERVER]\n");
#else
        outs("usage: nslookup [-type=TYPE] NAME|ADDRESS [SERVER]\n");
#endif
        return 1;
    }
    if (type == 0) type = given ? T_PTR : T_A;

    len = query(m, srv, name, type);
    if (len == 0) return 1;
    rc = m[3] & 15;
#ifdef DNS_NSLOOKUP
    printf("Server:  %s\n\n", srv);
#endif
#ifdef DNS_DIG
    if (!shrt) printf(";; status: %u  answers: %u  server: %s (TCP)\n", rc, w16(m + 6), srv);
#endif
    if (rc != 0) {
#ifdef DNS_DIG
        if (shrt) return 1;
        if (rc == 3) outs(";; NXDOMAIN: no such name\n");
#else
        outs(name);
        if (rc == 3) outs(" not found (NXDOMAIN)\n");
        else printf(": server error %u\n", rc);
#endif
        return 1;
    }
    o = 12;
    for (cnt = w16(m + 4); cnt > 0; cnt--) o = skipname(m, len, o) + 4;
    for (cnt = w16(m + 6); cnt > 0 && o + 10 < len; cnt--) {
        n = skipname(m, len, o);
        if (n + 10 > len) break;
        t = w16(m + n);
        ttl = ((unsigned long)w16(m + n + 4) << 16) | (unsigned long)w16(m + n + 6);
        rc = w16(m + n + 8);            /* the length of the data */
        if (n + 10 + rc > len) { outs(";; reply cut at 448 bytes\n"); break; }
        hit = 1;
#ifdef DNS_DIG
        if (!shrt) {
            outname(m, len, o);
            printf("\t%lu\tIN\t", ttl);
            outtype(TYPES, t);
            putchar('\t');
        }
        rdata(m, len, n + 10, t, rc);
#elif defined(DNS_HOST)
        outname(m, len, o);
        if (t == T_A) outs(" has address ");
        else if (t == T_AAAA) outs(" has IPv6 address ");
        else if (t == T_CNAME) outs(" is an alias for ");
        else if (t == T_MX) outs(" mail is handled by ");
        else if (t == T_PTR) outs(" domain name pointer ");
        else if (t == T_NS) outs(" name server ");
        else { putchar(' '); outtype(TYPES, t); putchar(' '); }
        rdata(m, len, n + 10, t, rc);
#else
        outs("Name:    ");
        outname(m, len, o);
        outs("\n");
        if (t == T_A || t == T_AAAA) outs("Address: ");
        else { outtype(TYPES, t); outs(" = "); }
        rdata(m, len, n + 10, t, rc);
#endif
        putchar('\n');
        o = n + 10 + rc;
    }
    if (!hit && !shrt) { outs(name); outs(" has no "); outtype(TYPES, type); outs(" record\n"); }
    return 0;
}

/* The buffers have a function of their own: SDCC reaches a variable next to them only the long way (IX is +-127). */
int main(int argc, char **argv)
{
    unsigned char m[BUFSZ + 2];
    char srv[40];                       /* 33 characters and ":53" */
    char rev[32];                       /* d.c.b.a.in-addr.arpa. */

    return run(argc, argv, m, srv, rev);
}
