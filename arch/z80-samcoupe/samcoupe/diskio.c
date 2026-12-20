/* diskio.c - FatFs disk I/O for the SAM Coupe's drive 1 (WD1772), polled, interrupts off for each 512B sector.
 *   I/O ports 0xE0-0xE3: command/status, track, sector, data for side 0; 0xE4-0xE7 the same with side 1 selected (address
 *   bit 2 is the side).  The WD1772 runs the motor itself (spin-up on the first command).
 *   The disk is 3.5" DD with 10 sectors a track: 80 cylinders, 2 sides, 512B sectors (ids 1-10).  Physical sector p:
 *   cylinder p / 20, side p / 10 % 2, id p % 10 + 1.  p = 0 is unused, the FAT12 volume starts at 1: FatFs sector s =
 *   p - 1 (mkdisk.py).  As MAME 0.264 models it (src/devices/bus/samcoupe/drive/floppy.cpp).
 */
#include "ff.h"
#include "diskio.h"

__sfr __at 0xE0 FCMD;
__sfr __at 0xE1 FTRK;
__sfr __at 0xE2 FSEC;
__sfr __at 0xE3 FDAT;
__sfr __at 0xE4 FCMD1;                 /* side 1 */

#define CMD(c)  (FCMD = (c))
#define STAT()  (FCMD)

static unsigned char restored;

/* the WD1770 needs a moment before its status shows the command */
static void fwait(void)
{
    unsigned char n = 40;
    while (n--)
        ;
    while (STAT() & 1)
        ;
}

static void restore(void)
{
    if (restored) return;
    restored = 1;
    CMD(0x00);                         /* restore (spin-up, 6ms steps) */
    fwait();
}

/* Move one sector's bytes on DRQ until the FDC is no longer busy; returns the byte count.  In assembly: a DD (MFM)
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
        ld      b, a                ; op: b0 write, b2 side 1 (the port base)
        ld      a, #0xE0
        bit     2, b
        jr      z, 0$
        ld      a, #0xE4
0$:     ld      c, a
        bit     0, b
        jr      nz, 2$
1$:     in      a, (c)
        rrca                        ; busy -> carry
        jr      nc, 3$
        rrca                        ; DRQ -> carry
        jr      nc, 1$
        inc     c
        inc     c
        inc     c
        ini
        dec     c
        dec     c
        dec     c
        jr      1$
2$:     in      a, (c)
        rrca
        jr      nc, 3$
        rrca
        jr      nc, 2$
        inc     c
        inc     c
        inc     c
        outi
        dec     c
        dec     c
        dec     c
        jr      2$
3$:     or      a
        sbc     hl, de
        ret
    __endasm;
}

static unsigned char sec512(unsigned p, unsigned char *buf, unsigned char op) __critical
{
    unsigned char cyl = 0, side, id, s, tries;
    unsigned cnt;

    while (p >= 20) { p -= 20; cyl++; }
    side = p >= 10;
    id = (unsigned char)(side ? p - 10 : p) + 1;
    restore();
    for (tries = 0; tries < 3; tries++) {
        if (FTRK != cyl) {
            FDAT = cyl;
            CMD(0x10);                 /* seek, no verify */
            fwait();
        }
        FSEC = id;
        if (side) FCMD1 = op ? 0xA0 : 0x80;
        else CMD(op ? 0xA0 : 0x80);
        cnt = xfer(buf, op | (side ? 4 : 0));
        fwait();
        s = STAT();                    /* (bit 7 is "motor on" on the WD1772) */
        if (cnt == 512 && !(s & (op ? 0x5C : 0x1C))) return 0;
        CMD(0x00);
        fwait();
    }
    return 1;
}

DSTATUS disk_initialize(BYTE pdrv) { (void)pdrv; return 0; }
DSTATUS disk_status(BYTE pdrv)     { (void)pdrv; return 0; }

static DRESULT rw(BYTE *buff, unsigned lba, UINT count, unsigned char op)
{
    unsigned n = 1 + lba;

    while (count--) {
        if (sec512(n, buff, op)) return RES_ERROR;
        buff += 512;
        n++;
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
