/* diskio.c - FatFs disk I/O for the NES cartridge: an SD card in SPI mode, bit-banged through the latch at
 * 0x5000 (crt0.s: sd_spi, sd_cs, sd_rdblk, sd_wrblk). One drive. */
#include "ff.h"
#include "diskio.h"

extern unsigned char sd_spi(unsigned char out);
extern void sd_cs(unsigned char high);
extern void sd_rdblk(unsigned char *buf);
extern void sd_wrblk(const unsigned char *buf);

static unsigned char sd_ok;       /* 1 = the card answered the start-up sequence */
static unsigned char sd_hc;       /* 1 = block addresses (SDHC), 0 = byte addresses */
static unsigned char sd_arg[4];   /* the argument of the next command, high byte first */

static void sd_end(void)
{
    sd_cs(1);
    sd_spi(0xFF);
}

/* a command; the R1 answer (0xFF = none). /CS stays low. */
static unsigned char sd_cmd(unsigned char c, unsigned char crc)
{
    unsigned char i, r;

    sd_cs(1);
    sd_spi(0xFF);
    sd_cs(0);
    sd_spi(0xFF);
    sd_spi(0x40 | c);
    sd_spi(sd_arg[0]);
    sd_spi(sd_arg[1]);
    sd_spi(sd_arg[2]);
    sd_spi(sd_arg[3]);
    sd_spi(crc);
    for (i = 10; i; i--) {
        r = sd_spi(0xFF);
        if (!(r & 0x80))
            return r;
    }
    return 0xFF;
}

static void sd_setarg(unsigned long lba)
{
    if (!sd_hc)
        lba <<= 9;
    sd_arg[0] = (unsigned char)(lba >> 24);
    sd_arg[1] = (unsigned char)(lba >> 16);
    sd_arg[2] = (unsigned char)(lba >> 8);
    sd_arg[3] = (unsigned char)lba;
}

DSTATUS disk_initialize(BYTE pdrv)
{
    unsigned char i, r;
    unsigned n;

    (void)pdrv;
    sd_ok = 0;
    sd_hc = 0;
    sd_cs(1);
    for (i = 10; i; i--)              /* 80 clocks with /CS high */
        sd_spi(0xFF);
    sd_arg[0] = sd_arg[1] = sd_arg[2] = sd_arg[3] = 0;
    for (i = 10; i; i--)
        if (sd_cmd(0, 0x95) == 1)     /* CMD0: idle */
            break;
    if (!i) {
        sd_end();
        return STA_NOINIT;
    }
    sd_arg[2] = 0x01;
    sd_arg[3] = 0xAA;
    r = sd_cmd(8, 0x87);              /* CMD8: version 2 cards answer with the pattern */
    if (r == 1) {
        for (i = 4; i; i--)
            sd_spi(0xFF);
        sd_hc = 0x40;                 /* ask for block addressing in ACMD41 */
    }
    for (n = 2000; n; n--) {
        sd_arg[0] = sd_arg[1] = sd_arg[2] = sd_arg[3] = 0;
        sd_cmd(55, 0xFF);
        sd_arg[0] = sd_hc;
        if (sd_cmd(41, 0xFF) == 0)    /* ACMD41: out of idle */
            break;
    }
    if (!n) {
        sd_end();
        return STA_NOINIT;
    }
    sd_arg[0] = 0;
    if (sd_hc) {
        sd_hc = 0;
        if (sd_cmd(58, 0xFF) == 0) {  /* CMD58: OCR, bit 30 = block addressing */
            if (sd_spi(0xFF) & 0x40)
                sd_hc = 1;
            sd_spi(0xFF);
            sd_spi(0xFF);
            sd_spi(0xFF);
        }
    }
    if (!sd_hc) {
        sd_arg[2] = 0x02;             /* CMD16: 512 byte blocks */
        sd_cmd(16, 0xFF);
    }
    sd_end();
    sd_ok = 1;
    return 0;
}

DSTATUS disk_status(BYTE pdrv)
{
    (void)pdrv;
    return sd_ok ? 0 : STA_NOINIT;
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
    unsigned n;

    (void)pdrv;
    for (; count; count--, sector++, buff += 512) {
        sd_setarg(sector);
        if (sd_cmd(17, 0xFF) != 0)
            break;
        for (n = 20000; n; n--)
            if (sd_spi(0xFF) == 0xFE)
                break;
        if (!n)
            break;
        sd_rdblk(buff);
        sd_spi(0xFF);                 /* CRC */
        sd_spi(0xFF);
    }
    sd_end();
    return count ? RES_ERROR : RES_OK;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
    unsigned n;

    (void)pdrv;
    for (; count; count--, sector++, buff += 512) {
        sd_setarg(sector);
        if (sd_cmd(24, 0xFF) != 0)
            break;
        sd_spi(0xFF);
        sd_spi(0xFE);
        sd_wrblk(buff);
        sd_spi(0xFF);
        sd_spi(0xFF);
        if ((sd_spi(0xFF) & 0x1F) != 0x05)
            break;
        for (n = 60000; n; n--)       /* busy */
            if (sd_spi(0xFF) == 0xFF)
                break;
        if (!n)
            break;
    }
    sd_end();
    return count ? RES_ERROR : RES_OK;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
    (void)pdrv; (void)cmd; (void)buff;
    return RES_OK;
}
