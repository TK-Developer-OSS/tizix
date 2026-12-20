#include "console.h"

/* ------------------------------------------------------------------
 * Layer 1 for the PC-6001mkII / PC-6601.
 *   Screen: N60 text mode, 32x16.  The VRAM is ordinary RAM at 0xE000 (crt0.s sets port 0xB0): 0x200 bytes of
 *     attributes (0 = text), then the characters at 0xE200 (ASCII from the CG ROM).  ESC [ H / J / K, CR, LF and
 *     BS as arch/z80-trs80.
 *   Keyboard: the sub CPU interrupts with vector 0x02 for each key (0x14 for a function key); kb_isr reads the code
 *     from port 0x90 (8255 A).  Letters: upper case, lower case with SHIFT (or CAPS on).  Cursor keys (0x1C-0x1F)
 *     become ESC [ C D A B.  F1-F10 give | > < { } \ ~ ` _ and Ctrl+C (fkeys[]).
 *   As MAME's pc6001mk2 has it (it runs there): the N60 screen at 0xE000 (port 0xC1 = 0x02, 0xB0 bits 1-2 = 01), the
 *     key codes.  PROVISIONAL: whether port 0x90 needs an acknowledge on a real machine; the function key aliases.
 * ------------------------------------------------------------------ */
__sfr __at 0x90 KEYD;

#define VRAM    ((unsigned char *)0xE200)
#define COLS    32
#define ROWS    16

static void vfill(unsigned char *p, unsigned n, unsigned char v)
{
    while (n--) *p++ = v;
}

static void scroll(void) __naked
{
    __asm
        ld      hl, #0xE200 + 32
        ld      de, #0xE200
        ld      bc, #32 * 15
        ldir
        ld      hl, #0xE200 + 32 * 15
        ld      de, #0xE200 + 32 * 15 + 1
        ld      bc, #31
        ld      (hl), #0x20
        ldir
        ret
    __endasm;
}

static unsigned char ccol, crow, in_esc, par[2], npar;

static void newline(void)
{
    if (++crow >= ROWS) {
        crow = ROWS - 1;
        scroll();
    }
}

static unsigned char inited;

static void screen_putc(unsigned char c)
{
    if (!inited) {
        inited = 1;
        vfill((unsigned char *)VRAM - 0x200, 0x200, 0);   /* attributes: 0 = text */
        vfill((unsigned char *)VRAM, COLS * ROWS, ' ');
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
                vfill((unsigned char *)VRAM, COLS * ROWS, ' ');
                ccol = crow = 0;
            } else if (c == 'K')
                vfill((unsigned char *)VRAM + crow * COLS + ccol, COLS - ccol, ' ');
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
        VRAM[crow * COLS + ccol] = c;
        if (++ccol >= COLS) { ccol = 0; newline(); }
    }
}

void con_putc(char c)
{
    screen_putc((unsigned char)c);
}

#define KQ      ((volatile unsigned char *)0x7800)   /* the key queue, 128 bytes between the sector cache (0x7200-0x77FF) and the IM 2 table */
#define KQMASK  127
static volatile unsigned char kqh, kqt;

static void kput(unsigned char k)
{
    if (((kqh + 1) & KQMASK) != kqt) { KQ[kqh] = k; kqh = (kqh + 1) & KQMASK; }
}

/* the function keys (vector 0x14, codes 0xF0-0xF9; F6-F10 = SHIFT + F1-F5) give the characters MAME's keyboard
 * cannot type (PROVISIONAL: a real PC-6001 keyboard has these keys, and they then come as their own codes) */
static const char fkeys[10] = { '|', '>', '<', '{', '}', '\\', '~', '`', '_', 3 };

extern unsigned char tape_busy;                 /* diskio.c */

void kb_isr(void)
{
    unsigned char k = KEYD;

    if (tape_busy) return;                      /* a tape byte, not a key */
    if (k >= 0xF0 && k <= 0xF9) k = fkeys[k - 0xF0];
    if (k >= 0x1C && k <= 0x1F) {            /* right left up down */
        kput(27);
        kput('[');
        k = "CDAB"[k - 0x1C];
    }
    if (k) kput(k);
}

/* s: show it at the top right; 0: put back what was there */
static unsigned char saved[6];

void con_status(const char *s)
{
    unsigned char i;

    for (i = 0; i < 6; i++) {
        if (s) {
            saved[i] = VRAM[COLS - 6 + i];
            VRAM[COLS - 6 + i] = s[i];
        } else
            VRAM[COLS - 6 + i] = saved[i];
    }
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
