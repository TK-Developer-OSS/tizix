/* diskio.c - FatFs disk I/O for the Enterprise 128's EXDOS card (WD1770), polled, interrupts off for each 512B sector.
 *   I/O ports: 0x10 command/status, 0x11 track, 0x12 sector, 0x13 data, 0x18 control (bit 0 drive 0, bit 4 side,
 *   bit 5 = 0 double density).  The WD1770 runs the motor itself (spin-up on the first command).
 *   The disk is 3.5" DD: 80 cylinders, 2 sides, 9 sectors of 512B (ids 1-9).  Physical sector p: cylinder p / 18,
 *   side p / 9 % 2, id p % 9 + 1.  p = 0 is unused, the FAT12 volume starts at 1: FatFs sector s = p - 1 (mkdisk.py).
 *   Drive 0 only.  As MAME 0.264 models the EXDOS card (src/devices/bus/ep64/exdos.cpp).
 */
#include "ff.h"
#include "diskio.h"

__sfr __at 0x10 FCMD;
__sfr __at 0x11 FTRK;
__sfr __at 0x12 FSEC;
__sfr __at 0x13 FDAT;
__sfr __at 0x18 FSEL;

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

static void select(unsigned char side)
{
    FSEL = side ? 0x11 : 0x01;         /* drive 0, double density */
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
        or      a
        jr      nz, 2$
1$:     in      a, (0x10)
        rrca                        ; busy -> carry
        jr      nc, 3$
        rrca                        ; DRQ -> carry
        jr      nc, 1$
        in      a, (0x13)
        ld      (hl), a
        inc     hl
        jr      1$
2$:     in      a, (0x10)
        rrca
        jr      nc, 3$
        rrca
        jr      nc, 2$
        ld      a, (hl)
        out     (0x13), a
        inc     hl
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

    while (p >= 18) { p -= 18; cyl++; }
    side = p >= 9;
    id = (unsigned char)(side ? p - 9 : p) + 1;
    select(side);
    for (tries = 0; tries < 3; tries++) {
        if (FTRK != cyl) {
            FDAT = cyl;
            CMD(0x10);                 /* seek, no verify */
            fwait();
        }
        FSEC = id;
        CMD(op ? 0xA0 : 0x80);
        cnt = xfer(buf, op);
        fwait();
        s = STAT();                    /* (bit 7 is "motor on" on the WD1770) */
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
