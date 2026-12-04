/* rtc.c - the MBC3 clock for the commands (drv_tbl 49, user/hwclock.c).
 *   unsigned char gb_rtc(unsigned char *buf, unsigned char wr)
 *   buf = 13 bytes in the caller's block (see crt0.s gb_rtc_io). The SRAM at 0xA000 is the clock while it is
 *   read, so the bytes go through a buffer in the work RAM. */
extern void gb_rtc_io(unsigned char *b, unsigned char wr);

static unsigned char rb[13];

unsigned char gb_rtc(unsigned char *buf, unsigned char wr)
{
    unsigned char i;

    if (wr)
        for (i = 0; i < 13; i++) rb[i] = buf[i];
    gb_rtc_io(rb, wr);
    if (!wr)
        for (i = 0; i < 13; i++) buf[i] = rb[i];
    return 0;
}
