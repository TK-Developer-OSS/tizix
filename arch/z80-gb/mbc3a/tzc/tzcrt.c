/* tzcrt.c - the runtime of tzcc/include/tizix.h that is not a kernel call, for the commands built by
 *   tzcc --tizix-user-sm83 (the same compiler: this file is position independent too).
 *   Written in the subset tzcc takes: no local of the same name in two functions, no division. */
#include "stdio.h"
#include "string.h"
#include "ctype.h"

void prs(char *prs_s)
{
    while (*prs_s) {
        putchar(*prs_s);
        prs_s++;
    }
}

/* by subtraction: no 32-bit division. pow10 as two tables of 16-bit halves is not needed: tzcc has long arrays */
static unsigned long pl_p10[10] = { 1000000000, 100000000, 10000000, 1000000, 100000, 10000, 1000, 100, 10, 1 };

void prnuml(unsigned long pl_v)
{
    unsigned char pl_i;
    unsigned char pl_d;
    unsigned char pl_lead;
    pl_lead = 1;
    for (pl_i = 0; pl_i < 10; pl_i++) {
        pl_d = 0;
        while (pl_v >= pl_p10[pl_i]) {
            pl_v = pl_v - pl_p10[pl_i];
            pl_d++;
        }
        if (pl_d || !pl_lead || pl_i == 9) {
            putchar('0' + pl_d);
            pl_lead = 0;
        }
    }
}

void prnum(unsigned pn_n)
{
    unsigned long pn_l;
    pn_l = pn_n;
    prnuml(pn_l);
}

/* HRAM 0xFF80: the base address of this command (crt0.s) */
unsigned getbase(void)
{
    unsigned *gb_p;
    gb_p = (unsigned *)0xFF80;
    return *gb_p;
}

unsigned char peek(unsigned pk_a)
{
    unsigned char *pk_p;
    pk_p = (unsigned char *)pk_a;
    return *pk_p;
}

void poke(unsigned po_a, unsigned char po_v)
{
    unsigned char *po_p;
    po_p = (unsigned char *)po_a;
    *po_p = po_v;
}

unsigned peekw(unsigned pw_a)
{
    unsigned *pw_p;
    pw_p = (unsigned *)pw_a;
    return *pw_p;
}

void pokew(unsigned pq_a, unsigned pq_v)
{
    unsigned *pq_p;
    pq_p = (unsigned *)pq_a;
    *pq_p = pq_v;
}

void absmove(unsigned am_d, unsigned am_s, unsigned am_n)
{
    unsigned char *am_dp;
    unsigned char *am_sp;
    am_dp = (unsigned char *)am_d;
    am_sp = (unsigned char *)am_s;
    while (am_n) {
        *am_dp = *am_sp;
        am_dp++;
        am_sp++;
        am_n--;
    }
}

void absmovd(unsigned ad_d, unsigned ad_s, unsigned ad_n)
{
    unsigned char *ad_dp;
    unsigned char *ad_sp;
    ad_dp = (unsigned char *)(ad_d + ad_n);
    ad_sp = (unsigned char *)(ad_s + ad_n);
    while (ad_n) {
        ad_dp--;
        ad_sp--;
        *ad_dp = *ad_sp;
        ad_n--;
    }
}

unsigned absscan(unsigned as_p, unsigned as_c, unsigned as_n)
{
    unsigned char *as_q;
    while (as_n) {
        as_q = (unsigned char *)as_p;
        if (*as_q == (unsigned char)as_c) break;
        as_p++;
        as_n--;
    }
    return as_p;
}

unsigned absrscan(unsigned ar_p, unsigned ar_c, unsigned ar_n)
{
    unsigned char *ar_q;
    while (ar_n) {
        ar_q = (unsigned char *)(ar_p - 1);
        if (*ar_q == (unsigned char)ar_c) break;
        ar_p--;
        ar_n--;
    }
    return ar_p;
}

unsigned callovl(unsigned co_a, unsigned co_g) { return 0; }

/* ---- string.h ---- */
int strlen(char *sl_s)
{
    int sl_n;
    sl_n = 0;
    while (*sl_s) {
        sl_s++;
        sl_n++;
    }
    return sl_n;
}

char *strcpy(char *sc_d, char *sc_s)
{
    char *sc_r;
    sc_r = sc_d;
    while (*sc_s) {
        *sc_d = *sc_s;
        sc_d++;
        sc_s++;
    }
    *sc_d = 0;
    return sc_r;
}

char *strncpy(char *sn_d, char *sn_s, int sn_n)
{
    char *sn_r;
    sn_r = sn_d;
    while (sn_n > 0 && *sn_s) {
        *sn_d = *sn_s;
        sn_d++;
        sn_s++;
        sn_n--;
    }
    while (sn_n > 0) {
        *sn_d = 0;
        sn_d++;
        sn_n--;
    }
    return sn_r;
}

char *strcat(char *st_d, char *st_s)
{
    char *st_r;
    st_r = st_d;
    while (*st_d) st_d++;
    while (*st_s) {
        *st_d = *st_s;
        st_d++;
        st_s++;
    }
    *st_d = 0;
    return st_r;
}

char *strncat(char *sa_d, char *sa_s, int sa_n)
{
    char *sa_r;
    sa_r = sa_d;
    while (*sa_d) sa_d++;
    while (sa_n > 0 && *sa_s) {
        *sa_d = *sa_s;
        sa_d++;
        sa_s++;
        sa_n--;
    }
    *sa_d = 0;
    return sa_r;
}

int strcmp(char *sm_a, char *sm_b)
{
    unsigned char sm_x;
    unsigned char sm_y;
    for (;;) {
        sm_x = *sm_a;
        sm_y = *sm_b;
        if (sm_x != sm_y) return sm_x - sm_y;
        if (sm_x == 0) return 0;
        sm_a++;
        sm_b++;
    }
}

int strncmp(char *sd_a, char *sd_b, int sd_n)
{
    unsigned char sd_x;
    unsigned char sd_y;
    while (sd_n > 0) {
        sd_x = *sd_a;
        sd_y = *sd_b;
        if (sd_x != sd_y) return sd_x - sd_y;
        if (sd_x == 0) return 0;
        sd_a++;
        sd_b++;
        sd_n--;
    }
    return 0;
}

char *strchr(char *sh_s, int sh_c)
{
    for (;;) {
        if (*sh_s == (char)sh_c) return sh_s;
        if (*sh_s == 0) return 0;
        sh_s++;
    }
}

char *strrchr(char *sr_s, int sr_c)
{
    char *sr_f;
    sr_f = 0;
    for (;;) {
        if (*sr_s == (char)sr_c) sr_f = sr_s;
        if (*sr_s == 0) return sr_f;
        sr_s++;
    }
}

char *strstr(char *ss_h, char *ss_n)
{
    char *ss_a;
    char *ss_b;
    if (*ss_n == 0) return ss_h;
    while (*ss_h) {
        ss_a = ss_h;
        ss_b = ss_n;
        while (*ss_a && *ss_b && *ss_a == *ss_b) {
            ss_a++;
            ss_b++;
        }
        if (*ss_b == 0) return ss_h;
        ss_h++;
    }
    return 0;
}

char *memset(char *ms_p, int ms_c, int ms_n)
{
    char *ms_r;
    ms_r = ms_p;
    while (ms_n > 0) {
        *ms_p = (char)ms_c;
        ms_p++;
        ms_n--;
    }
    return ms_r;
}

char *memcpy(char *mc_d, char *mc_s, int mc_n)
{
    char *mc_r;
    mc_r = mc_d;
    while (mc_n > 0) {
        *mc_d = *mc_s;
        mc_d++;
        mc_s++;
        mc_n--;
    }
    return mc_r;
}

char *memmove(char *mm_d, char *mm_s, int mm_n)
{
    if ((unsigned)mm_d > (unsigned)mm_s) {
        absmovd((unsigned)mm_d, (unsigned)mm_s, (unsigned)mm_n);
    } else {
        absmove((unsigned)mm_d, (unsigned)mm_s, (unsigned)mm_n);
    }
    return mm_d;
}

char *memchr(char *mh_s, int mh_c, int mh_n)
{
    while (mh_n > 0) {
        if (*mh_s == (char)mh_c) return mh_s;
        mh_s++;
        mh_n--;
    }
    return 0;
}

int memcmp(char *mp_a, char *mp_b, int mp_n)
{
    unsigned char mp_x;
    unsigned char mp_y;
    while (mp_n > 0) {
        mp_x = *mp_a;
        mp_y = *mp_b;
        if (mp_x != mp_y) return mp_x - mp_y;
        mp_a++;
        mp_b++;
        mp_n--;
    }
    return 0;
}

/* ---- ctype.h ---- */
int isdigit(int c1) { return c1 >= '0' && c1 <= '9'; }
int isupper(int c2) { return c2 >= 'A' && c2 <= 'Z'; }
int islower(int c3) { return c3 >= 'a' && c3 <= 'z'; }
int isalpha(int c4) { return isupper(c4) || islower(c4); }
int isalnum(int c5) { return isalpha(c5) || isdigit(c5); }
int isspace(int c6) { return c6 == ' ' || (c6 >= 9 && c6 <= 13); }
int isxdigit(int c7) { return isdigit(c7) || (c7 >= 'a' && c7 <= 'f') || (c7 >= 'A' && c7 <= 'F'); }
int isprint(int c8) { return c8 >= 0x20 && c8 < 0x7F; }
int isgraph(int c9) { return c9 > 0x20 && c9 < 0x7F; }
int iscntrl(int c10) { return (c10 >= 0 && c10 < 0x20) || c10 == 0x7F; }
int ispunct(int c11) { return isgraph(c11) && !isalnum(c11); }
int toupper(int c12) { return islower(c12) ? c12 - 0x20 : c12; }
int tolower(int c13) { return isupper(c13) ? c13 + 0x20 : c13; }
