#include "console.h"

/* ------------------------------------------------------------------
 * Layer 1 for the Amstrad PCW8256 (banks 0,1,2,7):
 *   Screen: 90x32 text on the 720x256 bitmap, 8x8 cells.  The screen is in banks 4 and 5, which the kernel does not
 *     map, so the drawing is done by hi.s (in bank 7 at 0xF000, interrupts off, private stack); this file only keeps
 *     the cursor and the ESC [ H / J / K, CR, LF, BS parsing and calls into hi.s.  Scrolling moves the roller RAM's
 *     start (hi.s).  hi.s also keeps a text copy of the screen (the shadow, 90x32 bytes at 0xF400) which the test reads.
 *   Keyboard: the 11 lines that the keyboard controller keeps at 0x3FF0 of bank 3 (hi.s copies them, 1 = pressed),
 *     scanned at every second 300Hz pulse (150Hz, kb_isr) so that a short press or a quick double press is seen,
 *     edge detected, no key repeat.  Shift gives the symbols printed on the keys,
 *     Alt + a letter is a control character (Alt + C = Break), Caps Lock toggles capitals, the cursor keys send
 *     ESC [ A-D, DEL< = backspace.  The PCW has no | \ ^ ~ ` keys: Extra + / # 6 - [ give them (our choice).
 *     The tables are in hi.s at 0xFF40 (keys.inc).
 * ------------------------------------------------------------------ */
#define HI_C    (*(volatile unsigned char *)0xF3F0)
#define HI_ROW  (*(volatile unsigned char *)0xF3F1)
#define HI_COL  (*(volatile unsigned char *)0xF3F2)
#define KBM     ((volatile const unsigned char *)0xF3C0)
#define KEYS    ((const unsigned char *)0xFF40)
#define KEYS_S  ((const unsigned char *)0xFF98)
#define COLS    90
#define ROWS    32
#define NLINE   11

static void hi_draw(void)    __naked { __asm jp 0xF000 __endasm; }
static void hi_clrrow(void)  __naked { __asm jp 0xF003 __endasm; }
static void hi_scroll(void)  __naked { __asm jp 0xF006 __endasm; }
static void hi_cursor(void)  __naked { __asm jp 0xF009 __endasm; }
static void hi_init(void)    __naked { __asm jp 0xF00C __endasm; }
static void hi_kbread(void)  __naked { __asm jp 0xF012 __endasm; }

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

void con_putc(char c)
{
    busy = 1;
    screen_putc((unsigned char)c);
    busy = 0;
}

/* ------------------------------------------------------------------ keyboard */
unsigned char isrdiv;                        /* crt0.s: counts the 300Hz pulses down to the 50Hz ticks */
unsigned char kbdiv;                         /* crt0.s: counts them down to the 150Hz key scans */
static unsigned char kprev[NLINE], caps;
#define KQ      ((volatile unsigned char *)0xF290)   /* the key queue, 128 bytes above hi.s's code (hi.s keeps it free) */
#define KQMASK  127
static volatile unsigned char kqh, kqt;

static void kput(unsigned char k)
{
    if (((kqh + 1) & KQMASK) != kqt) { KQ[kqh] = k; kqh = (kqh + 1) & KQMASK; }
}

/* Extra + key: the ASCII characters the PCW keyboard has no key for */
static unsigned char extra(unsigned char k)
{
    switch (k) {
    case '/': return '|';
    case '#': return '\\';
    case '6': return '^';
    case '-': return '~';
    case '[': return '`';
    }
    return 0;
}

void kb_isr(void)
{
    unsigned char r, i, m, k, b, sh, ct, ex, now;

    hi_kbread();
    sh = KBM[2] & 0x20;
    ct = KBM[10] & 0x80;                     /* Alt */
    ex = KBM[9] & 0x02;                      /* Extra */
    for (r = 0; r < NLINE; r++) {
        now = KBM[r];
        m = (unsigned char)(now & ~kprev[r]);
        kprev[r] = now;
        for (i = 0; m; i++, m >>= 1) {
            if (!(m & 1)) continue;
            b = r * 8 + i;
            if (b == 8 * 8 + 6) { caps ^= 1; continue; }          /* Caps Lock */
            if (ex) { k = extra(KEYS[b]); if (k) kput(k); continue; }
            k = sh ? KEYS_S[b] : KEYS[b];
            if (!k) continue;
            if (k & 0x80) { kput(27); kput('['); k &= 0x7F; }    /* cursor keys */
            else if (ct) {
                k = KEYS[b];
                if (k < 'a' || k > 'z') continue;
                k &= 0x1F;                                      /* Alt + letter */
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

int con_rx_ready(void)
{
    if (kqh != kqt) return 1;
    show_cursor();
    return 0;
}

unsigned char con_getc(void)
{
    unsigned char c;

    while (kqh == kqt) show_cursor();
    c = KQ[kqt];
    kqt = (kqt + 1) & KQMASK;
    return c;
}
