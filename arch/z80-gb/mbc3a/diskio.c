/* diskio.c - FatFs disk I/O for the Game Boy cartridge (ROM bank 0: FatFs calls it from its own banks).
 *
 *   The disk is in the cartridge flash (M29F160), which is erased by 64KB sectors and programmed by byte (flash.s).
 *   It starts at ROM bank 4 (GB_DISK_FIRST_BANK, the first 64KB sector after the kernel and FatFs) and is
 *   GB_DISK_NLOG + 2 physical sectors of 64KB. Each holds 127 disk sectors of 512 bytes and a header in its last
 *   512 bytes:
 *     a part of the disk:  'T' 'F', the part's number, a generation (2 bytes), a state (0xFE being filled,
 *                          0xFC valid, 0xF8 old). Part L = disk sectors L*127 .. L*127+126, in physical sector map[L].
 *     the log:             'T' 'L'; at 0x10 a table of 127 entries (part, place), one per slot of the log
 *     the spare:           erased
 *   Writing a disk sector: it goes to the next free slot of the log, then its entry is programmed. Both are in the
 *   flash when disk_write returns (nothing to do on a sync). Reading: the latest slot of the log for that part and
 *   place, else the part. A sector written again just takes another slot.
 *   When the log is full: every part with slots in it is rebuilt into the spare (the places from the log, the others
 *   from the part), marked valid, the old part marked old and erased (the next spare); then the log is erased and
 *   started again. That is the only time anything is erased: once per 127 sector writes.
 *   At start (disk_initialize) the headers are read: a part being filled or old is erased (the power went off),
 *   of two valid ones for the same part the later generation is kept, and the log's table is read back (an entry
 *   not complete is skipped; slots of parts rebuilt already are harmless: they hold what the part holds).
 *   tools/mkflashdisk.py lays a FAT image out this way. */
#include "ff.h"
#include "diskio.h"

extern void gb_romread(unsigned char *dst, unsigned char bank, unsigned off, unsigned n);
extern unsigned char gb_flash(unsigned op, unsigned bank, unsigned off, const void *src, unsigned n, unsigned sbank);

#define GB_DISK_FIRST_BANK 4
#ifndef GB_DISK_NLOG
#define GB_DISK_NLOG       8            /* the parts of 64KB (the Makefile passes it) */
#endif
#define NPHYS   (GB_DISK_NLOG + 2)
#define SPP     127                     /* disk sectors per physical sector, and slots of the log */
#define ST_FILL 0xFE
#define ST_OK   0xFC
#define ST_OLD  0xF8
#define NONE    0xFF
#define HOFF    0x3E00                  /* the header, in the 4th bank of a physical sector */
#define TOFF    (HOFF + 0x10)           /* the log's table */

static unsigned char map[GB_DISK_NLOG];
static unsigned char spare, logp, nlog, up;
static unsigned char lt[SPP * 2];       /* the log's table: part, place of each slot (0xFF = free) */
static unsigned char hdr[6];

#define PBANK(p)    (GB_DISK_FIRST_BANK + (unsigned)(p) * 4)
#define SBANK(p, i) (PBANK(p) + ((i) >> 5))
#define SOFF(i)     ((unsigned)((i) & 31) << 9)

static void rd_hdr(unsigned char p)
{
    gb_romread(hdr, PBANK(p) + 3, HOFF, 6);
}

static unsigned char set_state(unsigned char p, unsigned char st)
{
    hdr[5] = st;
    return gb_flash(0, PBANK(p) + 3, HOFF + 5, &hdr[5], 1, 0);
}

static unsigned char erase(unsigned char p)
{
    return gb_flash(1, PBANK(p), 0, 0, 0, 0);
}

/* program a disk sector (from RAM) or copy one (from another place in the flash), 64 bytes per call of gb_flash:
 * the interrupts are off during a call, and the VBlank (the pad, the soft keyboard) must not be missed */
static unsigned char put512(unsigned char bank, unsigned off, const unsigned char *src, unsigned char sbank, unsigned char op)
{
    unsigned char k;

    for (k = 0; k < 8; k++, off += 64, src += 64)
        if (gb_flash(op, bank, off, src, 64, sbank))
            return 1;
    return 0;
}

static const unsigned char log_magic[2] = { 'T', 'L' };

static unsigned char log_start(void)
{
    unsigned char k;

    for (k = 0; k < SPP * 2; k++)
        lt[k] = NONE;
    nlog = 0;
    return gb_flash(0, PBANK(logp) + 3, HOFF, log_magic, 2, 0);
}

/* the latest slot of the log for part l, place i; NONE if there is none */
static unsigned char latest(unsigned char l, unsigned char i)
{
    unsigned char k = nlog, *e;

    e = &lt[(unsigned)k * 2];
    while (k) {
        k--;
        e -= 2;
        if (e[0] == l && e[1] == i)
            return k;
    }
    return NONE;
}

/* rebuild part l into the spare: the places from the log, the others from the part */
static unsigned char rebuild(unsigned char l)
{
    unsigned char i, k, old = map[l];
    unsigned g;

    rd_hdr(old);
    g = (hdr[3] | (hdr[4] << 8)) + 1;
    hdr[0] = 'T';
    hdr[1] = 'F';
    hdr[2] = l;
    hdr[3] = (unsigned char)g;
    hdr[4] = (unsigned char)(g >> 8);
    hdr[5] = ST_FILL;
    if (gb_flash(0, PBANK(spare) + 3, HOFF, hdr, 6, 0))
        return 1;
    for (i = 0; i < SPP; i++) {
        k = latest(l, i);
        if (k == NONE ? put512(SBANK(spare, i), SOFF(i), (const unsigned char *)SOFF(i), SBANK(old, i), 2)
                      : put512(SBANK(spare, i), SOFF(i), (const unsigned char *)SOFF(k), SBANK(logp, k), 2))
            return 1;
    }
    if (set_state(spare, ST_OK))
        return 1;
    map[l] = spare;
    set_state(old, ST_OLD);
    if (erase(old))
        return 1;
    spare = old;
    return 0;
}

/* the log is full: rebuild the parts it has slots of, then empty it */
static unsigned char log_flush(void)
{
    unsigned char l, k;

    for (l = 0; l < GB_DISK_NLOG; l++) {
        for (k = 0; k < nlog; k++)
            if (lt[(unsigned)k * 2] == l)
                break;
        if (k < nlog && rebuild(l))
            return 1;
    }
    if (erase(logp))
        return 1;
    return log_start();
}

/* is slot k of the log erased (all 0xFF)? */
static unsigned char slot_blank(unsigned char k)
{
    unsigned char b[16], j;
    unsigned off;

    for (off = 0; off < 512; off += 16) {
        gb_romread(b, SBANK(logp, k), SOFF(k) + off, 16);
        for (j = 0; j < 16; j++)
            if (b[j] != 0xFF)
                return 0;
    }
    return 1;
}

static const unsigned char bad_entry[2] = { 0xFE, 0xFE };

DSTATUS disk_initialize(BYTE pdrv)
{
    unsigned char p, l, q, k;
    unsigned char blank[NPHYS];
    unsigned g;

    (void)pdrv;
    if (up)
        return 0;
    for (l = 0; l < GB_DISK_NLOG; l++)
        map[l] = NONE;
    spare = logp = NONE;
    /* the parts and the log; anything else is erased */
    for (p = 0; p < NPHYS; p++) {
        blank[p] = 0;
        rd_hdr(p);
        if (hdr[0] == 'T' && hdr[1] == 'F' && hdr[5] == ST_OK && hdr[2] < GB_DISK_NLOG) {
            l = hdr[2];
            if (map[l] == NONE) {
                map[l] = p;
                continue;
            }
            g = hdr[3] | (hdr[4] << 8);         /* two valid ones: keep the later generation, erase the other */
            q = map[l];
            rd_hdr(q);
            if ((unsigned)(g - (hdr[3] | (hdr[4] << 8))) < 0x8000u)
                map[l] = p;
            else
                q = p;
            erase(q);
            blank[q] = 1;
            continue;
        }
        if (hdr[0] == 'T' && hdr[1] == 'L' && logp == NONE) {
            logp = p;
            continue;
        }
        if (!(hdr[0] == 0xFF && hdr[1] == 0xFF && hdr[5] == 0xFF))
            erase(p);                           /* being filled or old, or a second log: the power went off */
        blank[p] = 1;
    }
    for (p = 0; p < NPHYS; p++) {
        if (!blank[p])
            continue;
        if (spare == NONE)
            spare = p;
        else if (logp == NONE) {
            logp = p;                           /* no log (it was being erased): a new one */
            if (log_start())
                return STA_NOINIT;
        }
    }
    for (l = 0; l < GB_DISK_NLOG; l++)
        if (map[l] == NONE)
            return STA_NOINIT;
    if (spare == NONE || logp == NONE)
        return STA_NOINIT;
    gb_romread(lt, PBANK(logp) + 3, TOFF, SPP * 2);
    for (nlog = 0; nlog < SPP && lt[(unsigned)nlog * 2] != NONE; nlog++)
        ;
    for (k = 0; k < nlog; k++)                  /* an entry that was not complete */
        if (lt[(unsigned)k * 2 + 1] == NONE)
            lt[(unsigned)k * 2] = NONE;
    if (nlog < SPP && !slot_blank(nlog)) {      /* the slot was written, its entry was not: skip it */
        if (gb_flash(0, PBANK(logp) + 3, TOFF + (unsigned)nlog * 2, bad_entry, 2, 0))
            return STA_NOINIT;
        lt[(unsigned)nlog * 2] = 0xFE;
        lt[(unsigned)nlog * 2 + 1] = 0xFE;
        nlog++;
    }
    up = 1;
    return 0;
}

DSTATUS disk_status(BYTE pdrv) { (void)pdrv; return up ? 0 : STA_NOINIT; }

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
    unsigned lba = (unsigned)sector;
    unsigned char l, i, k;

    (void)pdrv;
    for (; count; count--, lba++, buff += 512) {
        l = (unsigned char)(lba / SPP);
        i = (unsigned char)(lba % SPP);
        if (l >= GB_DISK_NLOG)
            return RES_ERROR;
        k = latest(l, i);
        if (k == NONE)
            gb_romread(buff, SBANK(map[l], i), SOFF(i), 512);
        else
            gb_romread(buff, SBANK(logp, k), SOFF(k), 512);
    }
    return RES_OK;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
    unsigned lba = (unsigned)sector;
    unsigned char l, i, *e;

    (void)pdrv;
    for (; count; count--, lba++, buff += 512) {
        l = (unsigned char)(lba / SPP);
        i = (unsigned char)(lba % SPP);
        if (l >= GB_DISK_NLOG)
            return RES_ERROR;
        if (nlog == SPP && log_flush())
            return RES_ERROR;
        if (put512(SBANK(logp, nlog), SOFF(nlog), buff, 0, 0))
            return RES_ERROR;
        e = &lt[(unsigned)nlog * 2];
        e[0] = l;
        e[1] = i;
        if (gb_flash(0, PBANK(logp) + 3, TOFF + (unsigned)nlog * 2, e, 2, 0))
            return RES_ERROR;
        nlog++;
    }
    return RES_OK;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
    (void)pdrv;
    if (cmd == CTRL_SYNC)
        return RES_OK;                          /* every write is in the flash already */
    if (cmd == GET_SECTOR_COUNT) {
        *(LBA_t *)buff = (LBA_t)GB_DISK_NLOG * SPP;
        return RES_OK;
    }
    if (cmd == GET_SECTOR_SIZE) {
        *(WORD *)buff = 512;
        return RES_OK;
    }
    if (cmd == GET_BLOCK_SIZE) {
        *(DWORD *)buff = 1;
        return RES_OK;
    }
    return RES_OK;
}

/* /dev/fda: the raw sectors of the disk (src/dev.c), op 0 = read, 1 = write. 0 = done. */
unsigned char disk_raw_rw(unsigned char drive, unsigned char *buf, unsigned sect, unsigned char op)
{
    (void)drive;
    if (op)
        return disk_write(0, buf, sect, 1) == RES_OK ? 0 : 1;
    return disk_read(0, buf, sect, 1) == RES_OK ? 0 : 1;
}
