/* hwclock.c - the Game Boy hwclock: the MBC3 clock of the cartridge (/etc/rc runs it at boot).
 *   hwclock                  set the system time from the clock
 *   hwclock -w               set the clock from the system time
 *   hwclock -s YYYYMMDDhhmm[ss]   set both (UTC)
 *
 *   The MBC3 counts seconds, minutes, hours and days (9 bits and a carry), not a date. So the clock is
 *   started from zero when it is set, and the Unix time of that zero is kept beside it, in the SRAM
 *   (gb_rtc, kernel rtc.c / crt0.s gb_rtc_io): now = base + days * 86400 + hours * 3600 + minutes * 60 + seconds.
 *   After 256 days the base is moved up and the clock started from zero again (before the 511-day counter
 *   overflows twice). */
#include "stdio.h"
#include "string.h"

extern unsigned char gb_rtc(unsigned char *buf, unsigned char wr);

static unsigned char b[13];                 /* RTC 0x08..0x0C, then 'R' 'T' base(4, little endian) 0 0 */
static const unsigned char mdays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

static void start(unsigned long t)          /* the clock from zero, t = its base */
{
    unsigned char i;

    for (i = 0; i < 5; i++) b[i] = 0;
    b[5] = 'R';
    b[6] = 'T';
    b[7] = (unsigned char)t;
    b[8] = (unsigned char)(t >> 8);
    b[9] = (unsigned char)(t >> 16);
    b[10] = (unsigned char)(t >> 24);
    b[11] = b[12] = 0;
    gb_rtc(b, 1);
}

static int num(const char *s, unsigned char n)  /* n digits, -1 if not */
{
    int v = 0;

    while (n--) {
        if (*s < '0' || *s > '9') return -1;
        v = v * 10 + (*s++ - '0');
    }
    return v;
}

static int parse(const char *s, unsigned long *t)
{
    int y, mo, d, h, mi, se;
    unsigned days;
    unsigned char i, n;

    n = (unsigned char)strlen(s);
    if (n != 12 && n != 14) return -1;
    y = num(s, 4); mo = num(s + 4, 2); d = num(s + 6, 2); h = num(s + 8, 2); mi = num(s + 10, 2);
    se = n == 14 ? num(s + 12, 2) : 0;
    if (y < 1970 || y > 2099 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 ||
        mi < 0 || mi > 59 || se < 0 || se > 59)
        return -1;
    days = 0;
    for (n = 0; n < (unsigned char)(y - 1970); n++)
        days += (n & 3) == 2 ? 366 : 365;   /* 1972 = 1970 + 2 is a leap year (no 2100 rule: up to 2099) */
    for (i = 1; i < mo; i++) {
        days += mdays[i - 1];
        if (i == 2 && !(y & 3)) days++;
    }
    days += d - 1;
    *t = (unsigned long)days * 86400UL + (unsigned long)h * 3600UL + (unsigned)mi * 60u + se;
    return 0;
}

int main(int argc, char **argv)
{
    unsigned long t;
    unsigned days;

    if (argc > 0) {                         /* tizix: argv[0] is the first argument, not the name */
        if (!strcmp(argv[0], "-w") && argc == 1) {
            start(time_get());
            return 0;
        }
        if (!strcmp(argv[0], "-s") && argc == 2 && !parse(argv[1], &t)) {
            time_set(t);
            start(t);
            return 0;
        }
        puts("usage: hwclock [-w | -s YYYYMMDDhhmm[ss]]");
        return 1;
    }
    gb_rtc(b, 0);
    if (b[5] != 'R' || b[6] != 'T') {
        puts("hwclock: clock not set (hwclock -s YYYYMMDDhhmm)");
        return 1;
    }
    if (b[0] > 59 || b[1] > 59 || b[2] > 23) {
        puts("hwclock: bad clock");
        return 1;
    }
    days = b[3] | ((unsigned)(b[4] & 1) << 8);
    if (b[4] & 0x80) days += 512;
    t = (unsigned long)b[7] | ((unsigned long)b[8] << 8) | ((unsigned long)b[9] << 16) | ((unsigned long)b[10] << 24);
    t += (unsigned long)days * 86400UL + (unsigned long)b[2] * 3600UL + (unsigned)b[1] * 60u + b[0];
    time_set(t);
    if (days >= 256)
        start(t);
    return 0;
}
