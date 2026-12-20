/* ------------------------------------------------------------------
 * diskio.c - the Sharp MZ-700 FatFs volume, read only, from the cassette tape.
 *
 *   The tape (tools/mktape.py): the kernel as a standard MZF file (the monitor loads it), then the sectors of the FAT
 *   volume in our own fast format, each block carrying its sector number, and an end-of-tape block (sector 0xFFFF).
 *   Only the sectors in use are on the tape, the directory sectors first.  A read hunts forward for the sector it wants;
 *   past the end-of-tape block (or after a long silence) it shows REWIND at the top right of the screen and keeps
 *   reading: rewind to the start of the volume part and press PLAY.  Writes: the volume is read only (FatFs is built
 *   with FF_FS_READONLY = 1, fsro.c).  The FAT sector (one) is read with the boot sector and kept in RAM, so following
 *   a cluster chain never needs the tape to go back.
 *
 *   Fast format, bit = one half wave (the level flips every bit): 0 = 4 samples at 44.1kHz (91us), 1 = 8 samples.
 *   A byte = 8 bits MSB first + one long half wave (stop, ignored: the time to store the byte).  A block = 600 zeros,
 *   0xA5, sector (2 bytes, low first), 512 bytes, the 16-bit sum of the sector and data bytes (low first).  A run of more
 *   than 16 zeros only occurs in the lead-in (every byte ends with a long half wave), so the hunt cannot be fooled by
 *   the data.  The reader runs with interrupts off and the I/O mapped in (OUT E3: 0xD000-0xFFFF are VRAM and I/O then),
 *   on its own stack in the kernel's RAM; each byte is stored with RAM mapped back for a moment, so the destination
 *   may be anywhere.
 *
 *   Motor: the tape motor is a flip-flop toggled by pulses on 8255 PC3 and read back on PC4.  MAME does not emulate it
 *   (the tape runs while PLAY is pressed), so the state wanted is also kept at 0xF3F0 (0xA1 on, 0xA0 off), and a rewind
 *   request at 0xF3F1 (0xA1); the test harness (python/test_z80_sharpmz.lua) plays the motor and the user from these.
 *   Block 7 (0xF000-0xFFFF) is not process memory on this port: the FAT copy is at 0xF800, the last 3 sectors read at
 *   0xFA00-0xFFFF, the screen shadow at 0xF400.
 *
 *   While a read goes on (tape_busy) the timer interrupt counts the tick but does not switch tasks (crt0.s): between
 *   two blocks there is only the 54 ms lead-in, and a task switch away would miss the next block every time.
 *
 *   PROVISIONAL: the motor pulse timing (from memory), the timing margins of the reader on a real deck (only MAME),
 *   ticks are lost while a block is read (about 0.7 s with interrupts off), so the clock runs slow while the tape moves.
 * ------------------------------------------------------------------ */
#include <string.h>
#include "ff.h"
#include "diskio.h"

#define MOTOR   (*(volatile unsigned char *)0xF3F0)
#define REWREQ  (*(volatile unsigned char *)0xF3F1)
#define FATSEC  1                       /* mkfatdisk.sh: 1 reserved sector, one FAT of one sector */
#define T_END   0xFFFFu                 /* tape_blk(): the end-of-tape block */
#define T_QUIET 0xFFFEu                 /*   no signal for about 3 ms */
#define T_BAD   0xFFFDu                 /*   the wanted sector, bad sum */

void con_status(const char *s);

#define fatbuf  ((unsigned char *)0xF800)   /* block 7: kernel data must end below the work area at 0x8400 */
static unsigned char fatok;
unsigned char tape_busy;                /* crt0.s: no task switch while set */
static unsigned tb_want, tb_sec, tb_sum, tb_sp, tb_ck;
static unsigned char *tb_dst;
static unsigned char tb_match;
static unsigned char tb_stack[24];

/* read the next block from the tape; store its 512 data bytes at dst when it is sector `want'.  Returns the sector
 * number (want: stored and the sum is right), T_END, T_QUIET or T_BAD. */
static unsigned tape_blk(unsigned char *dst, unsigned want) __naked
{
    (void)dst; (void)want;
    __asm
        ld      hl, #2
        add     hl, sp
        ld      e, (hl)
        inc     hl
        ld      d, (hl)
        inc     hl
        ld      (_tb_dst), de
        ld      e, (hl)
        inc     hl
        ld      d, (hl)
        ld      (_tb_want), de
        ld      a, i                    ; P/V = IFF2
        push    af
        di
        ld      (_tb_sp), sp
        ld      sp, #_tb_stack + 24
        out     (0xE3), a               ; VRAM + I/O in
        call    tb_blk
        out     (0xE1), a               ; RAM back
        ld      sp, (_tb_sp)
        pop     af
        ret     po
        ei
        ret

    ; ---- one half wave: B = the level now (0 / 0x20), HL = 0xE002.  Returns carry = the bit (1 = long). ----
    tb_hw:
        ld      c, #0
    1$: inc     c
        jr      z, tb_quiet             ; 256 rounds (about 3 ms): no signal
        ld      a, (hl)
        and     #0x20
        cp      b
        jr      z, 1$                   ; 41 T a round: 0 = about 7, 1 = about 15
        ld      b, a
        ld      a, c
        cp      #10                     ; carry when short
        ccf
        ret
    tb_quiet:
        ld      sp, #_tb_stack + 22     ; back to tape_blk (its return address is there)
        ld      hl, #0xFFFE
        ret

    ; ---- 8 bits, MSB first -> A, then the sum, then the stop half wave.  Keeps E. ----
    tb_byte:
        ld      d, #1                   ; a 1 that falls out after 8 shifts
    2$: call    tb_hw
        rl      d
        jr      nc, 2$
    tb_byte7:
        push    hl
        ld      hl, (_tb_sum)
        ld      a, d
        add     a, l
        ld      l, a
        jr      nc, 3$
        inc     h
    3$: ld      (_tb_sum), hl
        pop     hl
        ld      a, d
        ret

    tb_blk:
        ld      hl, #0xE002
        ld      a, (hl)
        and     #0x20
        ld      b, a
    tb_hunt:
        ld      e, #0                   ; zeros in a row (to 255)
    4$: call    tb_hw
        jr      c, 5$
        inc     e
        jr      nz, 4$
        dec     e
        jr      4$
    5$: ld      a, e
        cp      #32
        jr      c, tb_hunt
        ld      d, #3                   ; the 1 just read is the first bit of 0xA5
    6$: call    tb_hw
        rl      d
        jr      nc, 6$
        ld      a, d
        cp      #0xA5
        jr      nz, tb_hunt
        call    tb_hw                   ; stop
        ld      hl, #0
        ld      (_tb_sum), hl
        ld      hl, #0xE002
        call    tb_byte
        ld      (_tb_sec), a
        call    tb_hw
        call    tb_byte
        ld      (_tb_sec + 1), a
        ld      de, (_tb_want)
        ld      a, (_tb_sec)
        xor     e
        ld      e, a
        ld      a, (_tb_sec + 1)
        xor     d
        or      e
        sub     #1                      ; carry when they are the same
        sbc     a, a
        ld      (_tb_match), a
        call    tb_hw
        ld      a, #2                   ; 2 x 256 bytes
    7$: push    af
        ld      e, #0
    8$: call    tb_byte
        ld      c, a
        ld      a, (_tb_match)
        or      a
        jr      z, 9$
        push    hl
        ld      hl, (_tb_dst)
        out     (0xE1), a
        ld      (hl), c
        out     (0xE3), a
        inc     hl
        ld      (_tb_dst), hl
        pop     hl
    9$: call    tb_hw                   ; stop
        dec     e
        jr      nz, 8$
        pop     af
        dec     a
        jr      nz, 7$
        ld      de, (_tb_sum)
        push    de
        call    tb_byte
        ld      (_tb_ck), a
        call    tb_hw
        call    tb_byte
        ld      (_tb_ck + 1), a
        call    tb_hw
        pop     de
        ld      hl, (_tb_ck)
        or      a
        sbc     hl, de
        ld      hl, (_tb_sec)
        ret     z
        ld      a, (_tb_match)
        or      a
        ret     z                       ; another sector with a bad sum: skipped anyway
        ld      hl, #0xFFFD
        ret
    __endasm;
}

/* the motor flip-flop: a pulse on PC3 toggles it, PC4 reads it (1 = running) */
static void motor(unsigned char on) __naked
{
    (void)on;
    __asm
        ld      hl, #2
        add     hl, sp
        ld      c, (hl)
        ld      a, c
        or      #0xA0
        ld      (0xF3F0), a             ; for the harness (RAM, mapped now)
        ld      a, i
        di
        push    af
        out     (0xE3), a
        ld      a, (0xE002)
        and     #0x10
        jr      z, 1$
        ld      a, #1
    1$: xor     c
        jr      z, 3$                   ; already so
        ld      hl, #0xE003
        ld      (hl), #0x07             ; PC3 = 1
        ld      b, #0
    2$: djnz    2$
        ld      (hl), #0x06             ; PC3 = 0
    3$: out     (0xE1), a
        pop     af
        ret     po
        ei
        ret
    __endasm;
}

/* one sector from the tape to b: hunt forward; past the end, ask for a rewind and go on */
static void fetch(BYTE *b, unsigned s)
{
    unsigned r;
    unsigned char prompted = 0, quiet = 0;

    tape_busy = 1;
    motor(1);
    for (;;) {
        r = tape_blk(b, s);
        if (r == s) break;
        if (r == T_QUIET && ++quiet < 200) continue;   /* 200 x 3 ms: the motor may be starting */
        quiet = 0;
        if (r == T_END || r == T_QUIET) {
            if (!prompted) con_status("REWIND");
            prompted = 1;
            REWREQ = 0xA1;
        }
    }
    motor(0);
    tape_busy = 0;
    if (prompted) con_status(0);
}

/* the last NC sectors read from the tape, in block 7 (0xFA00-0xFFFF): FatFs (FF_FS_TINY) reads a directory sector,
 * the FAT, then the same directory sector again; without this every such read is a whole pass of the tape */
#define NC      3
#define cbuf(i) ((unsigned char *)0xFA00 + (i) * 512)
static unsigned csec[NC] = { 0xFFFF, 0xFFFF, 0xFFFF };
static unsigned char cnext;

/* the FAT sector is kept: it is read right after the boot sector (the next block on the tape) */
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
    if (!s && !fatok) {
        fetch(fatbuf, FATSEC);
        fatok = 1;
    }
}

DSTATUS disk_initialize(BYTE pdrv) { (void)pdrv; return 0; }
DSTATUS disk_status(BYTE pdrv)     { (void)pdrv; return 0; }

unsigned char disk_raw_rw(unsigned char drive, unsigned char *buf, unsigned sect, unsigned char op)
{
    (void)drive;
    if (op) return 1;                   /* no writing */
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
