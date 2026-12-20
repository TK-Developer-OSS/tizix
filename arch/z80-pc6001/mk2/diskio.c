/* ------------------------------------------------------------------
 * diskio.c - the PC-6001mkII FatFs volume, read only, from the cassette tape.
 *
 *   The sub CPU (an 8049) reads the tape and hands the main CPU one byte at a time: interrupt vector 0x08, the byte
 *   at port 0x90; vector 0x12 at the end of the tape.  Port 0xB0 bit 3 is PLAY (0 -> 1) / STOP.
 *   The tape (tools/mktape.py): the kernel blocks (for our stand-in ROM), then the sectors of the FAT volume that are in
 *   use, the directories first, then an end block (sector 0xFFFF).  A block = 'T' 'Z' 0xA5, the sector (low first),
 *   512 bytes, the 16-bit sum of the sector and data bytes.  A read hunts forward for its sector; at the end of the tape
 *   it shows REWIND at the top right and presses PLAY again (MAME rewinds the tape itself at its end; on a real deck
 *   rewind it then).  FatFs is read only (FF_FS_READONLY = 1, fsro.c).  The FAT sector (read with the boot sector) and
 *   the last three sectors read are kept in RAM (0x7000-0x77FF, above the kernel).
 *   The bytes are taken by the interrupt into a ring (0x7F00); a read turns the interrupts on (the kernel mounts the
 *   volume before it does), and points the timer vector at a handler that only counts the tick (no task switch, there
 *   may be no task yet).  MAME stops the timer interrupt while the tape plays anyway (the clock stands still then).
 *
 *   The end of the tape is also taken as about 1.5 s without a byte: MAME's keyboard emulation can replace the
 *   0x12 vector with a key vector (a key released while the tape played is only noticed when it stops), and that key
 *   (a tape byte at port 0x90) is dropped by console.c while a read goes on.
 *
 *   PROVISIONAL: whether port 0x90 must be acknowledged on a real machine, how a real deck is told to stop and start
 *   (only MAME's PLAY / STOP latch), the speed of a real 8049 (MAME: 100 bytes a second).
 * ------------------------------------------------------------------ */
#include <string.h>
#include "ff.h"
#include "diskio.h"

#define FATSEC  1                               /* mkfatdisk.sh: 1 reserved sector, one FAT of one sector */
#define fatbuf  ((unsigned char *)0x7000)
#define NC      3
#define cbuf(i) ((unsigned char *)0x7200 + (i) * 512)
#define RING    ((volatile unsigned char *)0x7F00)

void con_status(const char *s);
void plt_interrupt(void);

static unsigned csec[NC] = { 0xFFFF, 0xFFFF, 0xFFFF };
static unsigned char cnext, fatok;
volatile unsigned char tape_h, tape_t, tape_e; /* ring head (the ISR), tail, the end of the tape seen */
unsigned char port_b0 = 0x02;
unsigned tape_want;
unsigned char tape_busy;                        /* console.c: no keys while set (port 0x90 holds tape bytes) */                             /* the sector being looked for (for a debugger / the harness) */                   /* crt0.s: timer on, N60 VRAM at 0xE000, tape stopped */

__sfr __at 0xB0 SYSL;

/* vector 0x08: one byte from the tape */
void tape_rx(void) __naked
{
    __asm
        push    af
        push    hl
        ld      hl, #_tape_h
        ld      l, (hl)
        ld      h, #0x7F
        in      a, (0x90)
        ld      (hl), a
        ld      hl, #_tape_h
        inc     (hl)
        pop     hl
        pop     af
        ei
        reti
    __endasm;
}

/* vector 0x12: the end of the tape */
void tape_end(void) __naked
{
    __asm
        push    af
        ld      a, #1
        ld      (_tape_e), a
        pop     af
        ei
        reti
    __endasm;
}

/* the timer while a read goes on: count the tick, no task switch (the kernel may still be starting, with no task) */
static void tick_isr(void) __naked
{
    __asm
        push    af
        push    bc
        push    de
        push    hl
        call    _plt_interrupt
        pop     hl
        pop     de
        pop     bc
        pop     af
        ei
        reti
    __endasm;
}

/* interrupts on (the tape bytes come by interrupt); returns whether they were on */
static unsigned char irq_open(void) __naked
{
    __asm
        ld      a, i                    ; P/V = IFF2
        ld      l, #0
        jp      po, 1$
        inc     l
    1$: ei
        ret
    __endasm;
}

static void irq_close(void) __naked
{
    __asm
        di
        ret
    __endasm;
}

static void play(unsigned char on)
{
    port_b0 &= ~0x08;
    SYSL = port_b0;                             /* PLAY needs a 0 -> 1 change */
    if (on) {
        port_b0 |= 0x08;
        SYSL = port_b0;
    }
}

/* the next byte; -1 at the end of the tape */
static int getb(void)
{
    unsigned char c;
    unsigned n = 0;

    while (tape_h == tape_t)
        if (tape_e || !++n) {                   /* vector 0x12, or about 1.5 s without a byte (bytes come every 10 ms) */
            tape_e = 0;
            return -1;
        }
    c = RING[tape_t];
    tape_t++;
    return c;
}

/* the next block: its sector number (data stored at b when it is s and the sum is right, else 0xFFFD), 0xFFFE at the
 * end of the tape */
static unsigned block(BYTE *b, unsigned s)
{
    int c;
    unsigned sec, sum, i;
    unsigned char st = 0;

    for (;;) {                                  /* 'T' 'Z' 0xA5 */
        if ((c = getb()) < 0) return 0xFFFE;
        if (c == "TZ\xA5"[st]) {
            if (++st == 3) break;
        } else
            st = c == 'T';
    }
    if ((c = getb()) < 0) return 0xFFFE;
    sec = c;
    if ((c = getb()) < 0) return 0xFFFE;
    sec |= c << 8;
    sum = (sec & 0xFF) + (sec >> 8);
    for (i = 0; i < 512; i++) {
        if ((c = getb()) < 0) return 0xFFFE;
        sum += c;
        if (sec == s) b[i] = c;
    }
    if ((c = getb()) < 0) return 0xFFFE;
    i = c;
    if ((c = getb()) < 0) return 0xFFFE;
    i |= c << 8;
    return (sec == s && i != sum) ? 0xFFFD : sec;
}

static void fetch(BYTE *b, unsigned s)
{
    unsigned r, tv;
    unsigned char prompted = 0, was;

    __critical {
        tv = *(unsigned *)0x7E06;
        *(unsigned *)0x7E06 = (unsigned)tick_isr;
    }
    tape_want = s;
    tape_busy = 1;
    was = irq_open();
    tape_t = tape_h;
    tape_e = 0;
    play(1);
    for (;;) {
        r = block(b, s);
        if (r == s) break;
        if (r == 0xFFFE || r == 0xFFFF) {       /* the end: rewind, PLAY */
            if (!prompted) con_status("REWIND");
            prompted = 1;
            play(1);
        }
    }
    play(0);
    tape_busy = 0;
    irq_close();
    *(unsigned *)0x7E06 = tv;
    if (was) irq_open();
    if (prompted) con_status(0);
}

static void rdsec(BYTE *b, unsigned s)
{
    unsigned char i;

    for (i = 0; i < NC; i++)
        if (csec[i] == s) {
            memcpy(b, cbuf(i), 512);
            return;
        }
    if (s == FATSEC) {
        if (!fatok) fetch(fatbuf, FATSEC);
        fatok = 1;
        memcpy(b, fatbuf, 512);
        return;
    }
    fetch(b, s);
    memcpy(cbuf(cnext), b, 512);
    csec[cnext] = s;
    if (++cnext == NC) cnext = 0;
    if (!s && !fatok) {                         /* the FAT is the next block on the tape */
        fetch(fatbuf, FATSEC);
        fatok = 1;
    }
}

DSTATUS disk_initialize(BYTE pdrv) { (void)pdrv; return 0; }
DSTATUS disk_status(BYTE pdrv)     { (void)pdrv; return 0; }

unsigned char disk_raw_rw(unsigned char drive, unsigned char *buf, unsigned sect, unsigned char op)
{
    (void)drive;
    if (op) return 1;
    rdsec(buf, sect);
    return 0;
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
    (void)pdrv;
    while (count--) {
        rdsec(buff, (unsigned)sector++);
        buff += 512;
    }
    return RES_OK;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
    (void)pdrv; (void)buff; (void)sector; (void)count;
    return RES_WRPRT;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
    (void)pdrv; (void)buff;
    return cmd == CTRL_SYNC ? RES_OK : RES_PARERR;
}
