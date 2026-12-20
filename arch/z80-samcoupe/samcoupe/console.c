#include "console.h"

/* ------------------------------------------------------------------
 * Layer 1 for the SAM Coupe (RAM pages 0-3):
 *   Screen: 64x24 text on mode 3 (512x192, 2 bits a pixel), white on black, 8x8 cells.  The screen is pages 4-5,
 *     which the kernel does not map, so the drawing is done by hi.s (at 0xF000, interrupts off, private stack); this
 *     file only keeps the cursor and the ESC [ H / J / K, CR, LF, BS parsing and calls into hi.s.  hi.s also keeps a
 *     text copy of the screen (the shadow, 64x24 bytes at 0xF400) which the test reads.
 *   Keyboard: the 9 rows of the matrix (port FE, the row picked by a low address bit 8-15, bits 0-4; port F9 bits 5-7;
 *     row 8 = FE with no row picked), scanned at 50Hz from the ISR (kb_isr) and, since the short frame interrupt is lost
 *     under DI, also polled after each character drawn and in the idle loops (kb_poll); edge detected, no key repeat.  Shift and
 *     Symbol give the characters printed on the keys, CTRL + a letter is a control character (CTRL + C = Break), CAPS
 *     toggles capitals, the cursor keys send ESC [ A-D, DELETE = backspace, Symbol + INV = | (our choice).
 *     The tables are in hi.s at 0xFF00 (keys.inc).
 * ------------------------------------------------------------------ */
#define HI_C    (*(volatile unsigned char *)0xF3F0)
#define HI_ROW  (*(volatile unsigned char *)0xF3F1)
#define HI_COL  (*(volatile unsigned char *)0xF3F2)
#define KEYS    ((const unsigned char *)0xFF00)
#define KEYS_S  ((const unsigned char *)0xFF48)
#define KEYS_Y  ((const unsigned char *)0xFF90)
#define COLS    64
#define ROWS    24
#define NROW    9

static void hi_draw(void)    __naked { __asm jp 0xF000 __endasm; }
static void hi_clrrow(void)  __naked { __asm jp 0xF003 __endasm; }
static void hi_scroll(void)  __naked { __asm jp 0xF006 __endasm; }
static void hi_cursor(void)  __naked { __asm jp 0xF009 __endasm; }
static void hi_init(void)    __naked { __asm jp 0xF00C __endasm; }

static unsigned char ccol, crow, in_esc, par[2], npar, inited, curon;
/* set while con_putc runs.  show_cursor (always called with the interrupts off, from kgetchar's and con_break's loops)
 * must not draw then: a process preempted in the middle of con_putc would later erase the cursor at its new column and
 * leave the one drawn at the old column on the screen. */
static volatile unsigned char busy;

static void cell(unsigned char c, unsigned char row, unsigned char col)
{
    HI_C = c;
    HI_ROW = row;
    HI_COL = col;
    hi_draw();
}

static void newline(void)
{
    if (++crow >= ROWS) {
        crow = ROWS - 1;
        hi_scroll();
    }
}

static void screen_putc(unsigned char c)
{
    unsigned char i;

    if (!inited) {
        inited = 1;
        hi_init();
    }
    if (curon) {
        curon = 0;
        HI_ROW = crow;
        HI_COL = ccol;
        hi_cursor();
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
                hi_init();
                ccol = crow = 0;
            } else if (c == 'K')
                for (i = ccol; i < COLS; i++) cell(' ', crow, i);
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
        cell(c, crow, ccol);
        if (++ccol >= COLS) { ccol = 0; newline(); }
    }
}

static void kb_poll(void);

/* Drawing runs with DI (the screen is paged in at 0x0000), so the short frame interrupt is mostly lost while a program
 * such as vi redraws: the keys are polled after each character too. */
void con_putc(char c)
{
    busy = 1;
    screen_putc((unsigned char)c);
    busy = 0;
    kb_poll();
}

/* ------------------------------------------------------------------ keyboard */
static unsigned char kbnow[NROW], kprev[NROW], caps;
#define KQ      ((volatile unsigned char *)0xF290)   /* the key queue, 128 bytes above hi.s's code (hi.s keeps it free) */
#define KQMASK  127
static volatile unsigned char kqh, kqt;

/* the 9 matrix rows into kbnow[] (1 = pressed) */
static void kb_read(void) __naked
{
    __asm
        ld      hl, #_kbnow
        ld      b, #0xFE                ; row 0 (address bit 8 low)
1$:     ld      c, #0xFE
        in      a, (c)
        and     a, #0x1F
        ld      e, a
        ld      c, #0xF9
        in      a, (c)
        and     a, #0xE0
        or      a, e
        cpl
        ld      (hl), a
        inc     hl
        scf
        rl      b
        jr      c, 1$                   ; until the low bit has passed bit 15
        ld      bc, #0xFFFE             ; row 8: no row picked
        in      a, (c)
        or      a, #0xE0
        cpl
        ld      (hl), a
        ret
    __endasm;
}

static void kput(unsigned char k)
{
    if (((kqh + 1) & KQMASK) != kqt) { KQ[kqh] = k; kqh = (kqh + 1) & KQMASK; }
}

/* any key of rows 0-7 (one IN with all rows picked) and row 8: kb_poll compares them with the last scan's */
static unsigned char kball, kball8;
static unsigned char kb_any(void) __naked
{
    __asm
        ld      bc, #0x00FE
        in      a, (c)
        and     a, #0x1F
        ld      e, a
        ld      c, #0xF9
        in      a, (c)
        and     a, #0xE0
        or      a, e
        ld      l, a
        ret
    __endasm;
}
static unsigned char kb_any8(void) __naked
{
    __asm
        ld      bc, #0xFFFE
        in      a, (c)
        and     a, #0x1F
        ld      l, a
        ret
    __endasm;
}

static void kb_scan(void)
{
    unsigned char r, i, m, k, b, sh, sy, ct;

    kball = kb_any();
    kball8 = kb_any8();
    kb_read();
    sh = kbnow[0] & 0x01;
    sy = kbnow[7] & 0x02;
    ct = kbnow[8] & 0x01;
    for (r = 0; r < NROW; r++) {
        m = (unsigned char)(kbnow[r] & ~kprev[r]);
        kprev[r] = kbnow[r];
        for (i = 0; m; i++, m >>= 1) {
            if (!(m & 1)) continue;
            b = r * 8 + i;
            if (b == 3 * 8 + 7) { caps ^= 1; continue; }          /* CAPS */
            k = sy ? KEYS_Y[b] : sh ? KEYS_S[b] : KEYS[b];
            if (!k) continue;
            if (k & 0x80) { kput(27); kput('['); k &= 0x7F; }    /* cursor keys */
            else if (ct) {
                k = KEYS[b];
                if (k < 'a' || k > 'z') continue;
                k &= 0x1F;                                      /* Control + letter */
            } else if (caps && k >= 'a' && k <= 'z') k -= 32;
            kput(k);
        }
    }
}

static void show_cursor(void)
{
    if (!curon && inited && !busy) {
        curon = 1;
        HI_ROW = crow;
        HI_COL = ccol;
        hi_cursor();
    }
}

void kb_isr(void)
{
    kb_scan();
}

/* Called from the idle loops (kgetchar's wait loop calls con_rx_ready with DI).  The SAM frame interrupt is a short
 * pulse (as on the ZX), so it is lost whenever it falls inside a DI section (drawing, the disk, that loop): the keys are
 * polled here too, with a full scan only when something changed.  The scan always runs with DI (the ISR must not scan
 * at the same time); EI follows only if LD A,I said the interrupts were on. */
static void kb_poll(void) __naked
{
    __asm
        call    _kb_any
        ld      a, (_kball)
        cp      a, l
        jr      nz, 1$
        call    _kb_any8
        ld      a, (_kball8)
        cp      a, l
        ret     z
1$:     ld      a, i
        di
        push    af
        call    _kb_scan
        pop     af
        ret     po
        ei
        ret
    __endasm;
}

/* Wait for the next frame interrupt with the interrupts on, then restore the caller's state (only the idle paths get
 * here: on a mostly-DI loop the short interrupt pulse would be missed and the clock and the preemption would stall).
 * Saying "no key" after the wait keeps the callers' ordering rules (nothing is taken from the queue here). */
static void frame_wait(void) __naked
{
    __asm
        ld      a, i
        push    af
        ei
        halt
        pop     af
        ret     pe
        di
        ret
    __endasm;
}

int con_rx_ready(void)
{
    if (kqh == kqt) kb_poll();
    if (kqh != kqt) return 1;
    show_cursor();
    frame_wait();
    return 0;
}

unsigned char con_getc(void)
{
    unsigned char c;

    while (kqh == kqt) {
        show_cursor();
        kb_poll();
    }
    c = KQ[kqt];
    kqt = (kqt + 1) & KQMASK;
    return c;
}
