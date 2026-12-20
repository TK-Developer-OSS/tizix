/* diskio.c - FatFs disk I/O for the X1turbo floppy (MB8877, data bus not inverted), polled, interrupts off for each
 *   256B sector.  16-bit I/O ports: 0x0FF8 command/status, 0x0FF9 track, 0x0FFA sector, 0x0FFB data,
 *   0x0FFC drive select (bit 7 motor, bit 4 side, bits 0-1 drive).
 *   The disk is 2D: 40 cylinders, 2 sides, 16 sectors of 256B (ids 1-16).  Disk sector n: cylinder n / 32,
 *   side (n / 16) & 1, id n % 16 + 1.  Sector 0 is the IPL record, 1 unused, the FAT12 volume starts at 2:
 *   FatFs (512B) sector s = disk sectors 2+2s, 3+2s (see mkdisk.py).  Drive 0 only.
 *   Checked on MAME (x1turbo): drive select bit 7 motor, bit 4 side.
 */
#include "ff.h"
#include "diskio.h"

__sfr __banked __at 0x0FF8 FCMD;
__sfr __banked __at 0x0FF9 FTRK;
__sfr __banked __at 0x0FFA FSEC;
__sfr __banked __at 0x0FFB FDAT;
__sfr __banked __at 0x0FFC FSEL;

#define CMD(c)  (FCMD = (c))
#define STAT()  (FCMD)

static unsigned char motor_on;

static void fwait(void)
{
    unsigned char n = 40;
    while (n--)
        ;
    while (STAT() & 1)
        ;
}

static void spinup(void)
{
    unsigned n;

    FSEL = 0x80;                       /* motor on, drive 0, side 0 */
    if (motor_on) return;
    motor_on = 1;
    for (n = 0; n < 40000; n++)        /* about 0.5s at 4MHz */
        ;
    CMD(0x03);                         /* restore */
    fwait();
}

/* Move one sector's bytes on DRQ until the FDC is no longer busy; returns the byte count.  In assembly: a 2D (MFM)
 * byte comes every 32us (128 cycles at 4MHz), too fast for the C loop. */
static unsigned xfer(unsigned char *buf, unsigned char op) __naked
{
    (void)buf; (void)op;
    __asm
        ld      hl, #2
        add     hl, sp
        ld      e, (hl)
        inc     hl
        ld      d, (hl)
        inc     hl
        ld      a, (hl)
        ld      l, e
        ld      h, d                ; HL = buf, DE = start
        ld      b, #0x0F
        or      a
        jr      nz, 2$
1$:     ld      c, #0xF8
        in      a, (c)
        rrca                        ; busy -> carry
        jr      nc, 3$
        rrca                        ; DRQ -> carry
        jr      nc, 1$
        ld      c, #0xFB
        in      a, (c)
        ld      (hl), a
        inc     hl
        jr      1$
2$:     ld      c, #0xF8
        in      a, (c)
        rrca
        jr      nc, 3$
        rrca
        jr      nc, 2$
        ld      c, #0xFB
        ld      a, (hl)
        out     (c), a
        inc     hl
        jr      2$
3$:     or      a
        sbc     hl, de
        ret
    __endasm;
}

static unsigned char sec256(unsigned n, unsigned char *buf, unsigned char op) __critical
{
    unsigned char cyl = (unsigned char)(n >> 5), side = (unsigned char)((n >> 4) & 1), id = (unsigned char)((n & 15) + 1);
    unsigned char s, tries;
    unsigned cnt;

    spinup();
    FSEL = side ? 0x90 : 0x80;
    for (tries = 0; tries < 3; tries++) {
        if (FTRK != cyl) {
            FDAT = cyl;
            CMD(0x18);                 /* seek, no verify */
            fwait();
        }
        FSEC = id;
        CMD(op ? 0xA0 : 0x80);
        cnt = xfer(buf, op);
        fwait();
        s = STAT();
        if (cnt == 256 && !(s & (op ? 0xFC : 0x9C))) return 0;
        CMD(0x03);
        fwait();
    }
    return 1;
}

DSTATUS disk_initialize(BYTE pdrv) { (void)pdrv; return 0; }
DSTATUS disk_status(BYTE pdrv)     { (void)pdrv; return 0; }

static DRESULT rw(BYTE *buff, unsigned lba, UINT count, unsigned char op)
{
    unsigned n = 2 + 2 * lba;

    while (count--) {
        if (sec256(n, buff, op) || sec256(n + 1, buff + 256, op)) return RES_ERROR;
        buff += 512;
        n += 2;
    }
    return RES_OK;
}

unsigned char disk_raw_rw(unsigned char drive, unsigned char *buf, unsigned sect, unsigned char op)
{
    (void)drive;
    return rw(buf, sect, 1, op) == RES_OK ? 0 : 1;
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
    (void)pdrv;
    return rw(buff, (unsigned)sector, count, 0);
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
    (void)pdrv;
    return rw((BYTE *)buff, (unsigned)sector, count, 1);
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{ (void)pdrv; (void)cmd; (void)buff; return RES_OK; }
