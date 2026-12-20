#include "console.h"

/* ------------------------------------------------------------------
 * Layer 1 for the Sharp X1turbo.
 *   Screen: the text VRAM is in I/O space: characters at 0x3000 + offset (ASCII), attributes at 0x2000 + offset
 *     (0x07 = white).  40x25 as the IPL leaves it.  The attributes are set once; scrolling moves only the characters
 *     (an in / out loop, 16-bit port numbers through BC).  ESC [ H / J / K, CR, LF and BS as arch/z80-trs80.
 *   Keyboard: the sub CPU (8049) at I/O 0x1900.  Command 0xE6 returns two bytes, a status byte and the key's ASCII
 *     code (0 = none).  The 8255 port B (0x1A01) bit 6 = the sub CPU is busy taking a byte, bit 5 = no byte to read.
 *     Polled from the timer ISR every 4th tick (25 times a second), a new code is a new key (no repeat).
 *     Cursor keys (0x1C-0x1F) become ESC [ C D A B.
 *   Checked on MAME (x1turbo, its driver source): the 0xE6 protocol, port B bit 5, VRAM and attribute 0x07 = white.
 *   PROVISIONAL: the cursor key codes; that Sharp's IPL leaves the CRTC in 40x25 (our tools/ipl.s sets it).
 * ------------------------------------------------------------------ */
__sfr __banked __at 0x1900 SUBD;
__sfr __banked __at 0x1A01 PPIB;

#define COLS    40
#define ROWS    25
#define TVRAM   0x3000
#define AVRAM   0x2000

/* n bytes of v to I/O port, port+1, ... */
static void x1_fill(unsigned port, unsigned n, unsigned char v) __naked
{
    (void)port; (void)n; (void)v;
    __asm
        ld      hl, #2
        add     hl, sp
        ld      c, (hl)
        inc     hl
        ld      b, (hl)
        inc     hl
        ld      e, (hl)
        inc     hl
        ld      d, (hl)
        inc     hl
        ld      a, (hl)
        ex      de, hl                  ; HL = count, BC = port, A = value
        ld      e, a
    1$: ld      a, h
        or      l
        ret     z
        out     (c), e
        inc     bc
        dec     hl
        jr      1$
    __endasm;
}

static void scroll(void) __naked
{
    __asm
        ld      hl, #TVRAM + COLS
        ld      de, #COLS * (ROWS - 1)
    1$: ld      b, h
        ld      c, l
        in      a, (c)
        push    hl
        ld      bc, #-COLS
        add     hl, bc
        ld      b, h
        ld      c, l
        out     (c), a
        pop     hl
        inc     hl
        dec     de
        ld      a, d
        or      e
        jr      nz, 1$
        ret
    __endasm;
}

static unsigned char ccol, crow, in_esc, par[2], npar, inited;

static void newline(void)
{
    if (++crow >= ROWS) {
        crow = ROWS - 1;
        scroll();
        x1_fill(TVRAM + COLS * (ROWS - 1), COLS, ' ');
    }
}

static void screen_putc(unsigned char c)
{
    if (!inited) {
        inited = 1;
        x1_fill(AVRAM, COLS * ROWS, 0x07);
        x1_fill(TVRAM, COLS * ROWS, ' ');
    }
    if (in_esc == 2) {                       /* ESC [ params final */
        if (c >= '0' && c <= '9') par[npar] = par[npar] * 10 + (c - '0');
        else if (c == ';') npar = 1;
        else {
            in_esc = 0;
            if (c == 'H') {
                crow = par[0] ? par[0] - 1 : 0;
                ccol = par[1] ? par[1] - 1 : 0;
                if (crow >= ROWS) crow = ROWS - 1;
                if (ccol >= COLS) ccol = COLS - 1;
            } else if (c == 'J') {
                x1_fill(TVRAM, COLS * ROWS, ' ');
                ccol = crow = 0;
            } else if (c == 'K')
                x1_fill(TVRAM + crow * COLS + ccol, COLS - ccol, ' ');
        }
        return;
    }
    if (in_esc == 1) {
        in_esc = c == '[' ? 2 : 0;
        par[0] = par[1] = npar = 0;
        if (in_esc) return;
    }
    if (c == 27) in_esc = 1;
    else if (c == 13) ccol = 0;
    else if (c == 10) newline();
    else if (c == 8) { if (ccol) ccol--; }
    else if (c >= 32 && c < 127) {
        x1_fill(TVRAM + crow * COLS + ccol, 1, c);
        if (++ccol >= COLS) { ccol = 0; newline(); }
    }
}

void con_putc(char c)
{
    screen_putc((unsigned char)c);
}

#define KQ      ((volatile unsigned char *)0xF000)   /* the key queue, 128 bytes in block 7 (not process memory, MEMCHK_TOP_H) */
#define KQMASK  127
static volatile unsigned char kqh, kqt;
static unsigned char kdiv, kprev;

static void kput(unsigned char k)
{
    if (((kqh + 1) & KQMASK) != kqt) { KQ[kqh] = k; kqh = (kqh + 1) & KQMASK; }
}

/* wait while the 8255 port B bit is 1; 1 = gave up */
static unsigned char sub_wait(unsigned char bit)
{
    unsigned char n = 200;

    while (PPIB & bit)
        if (!--n) return 1;
    return 0;
}

void kb_isr(void)
{
    unsigned char k;

    if (++kdiv & 3) return;
    if (sub_wait(0x40)) return;
    SUBD = 0xE6;
    if (sub_wait(0x20)) return;
    k = SUBD;                                /* status byte (not used) */
    if (sub_wait(0x20)) return;
    k = SUBD;
    if (k == kprev) return;
    kprev = k;
    if (!k) return;
    if (k >= 0x1C && k <= 0x1F) {            /* right left up down */
        kput(27);
        kput('[');
        k = "CDAB"[k - 0x1C];
    }
    kput(k);
}

int con_rx_ready(void)
{
    return kqh != kqt;
}

unsigned char con_getc(void)
{
    unsigned char c;

    while (kqh == kqt)
        ;
    c = KQ[kqt];
    kqt = (kqt + 1) & KQMASK;
    return c;
}
