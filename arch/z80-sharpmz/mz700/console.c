#include "console.h"

/* ------------------------------------------------------------------
 * Layer 1 for the Sharp MZ-700.
 *   Memory: the kernel keeps 0xD000-0xFFFF as RAM (OUT E1).  VRAM (0xD000 characters, 0xD800 colours) and the
 *     memory-mapped I/O (8255 at 0xE000, 8253 at 0xE004) appear only after OUT E3.  The routines that need them are the
 *     small __naked ones below: they read their arguments, turn interrupts off, map the I/O in, do the work with
 *     registers only (the stack may be in 0xD000-0xEFFF, which is VRAM while mapped), map RAM back and restore the
 *     interrupt state.
 *   Screen: 40x25, one byte a cell in the MZ display code (not ASCII): asc2dc[] converts.  White on black: boot.s
 *     clears the screen and sets the colour plane once (the kernel only writes the character plane).
 *   The 8255 / 8253 are set up by boot.s too (the code is outside the kernel's 32KB).
 *     ESC [ H / J / K, CR, LF and BS are understood (as arch/z80-trs80).
 *   Keyboard: 8255 port A bits 0-3 select one of 10 rows, port B reads 8 keys (pressed = 0).  Scanned from the
 *     ISR (kb_isr), edge detected, no key repeat.  No serial port on a stock MZ-700.
 *
 *   The key matrix and the 8253 / interrupt wiring are as MAME's mz700 has them (it runs there).
 *   PROVISIONAL: the display codes of the symbols and of the lower case letters in asc2dc[] (written from memory; our
 *     stand-in font for MAME is built from this same table, so MAME cannot tell).
 *   The screen is also kept as ASCII at 0xF400 (40 x 25, block 7 is not process memory here), for the test harness.
 * ------------------------------------------------------------------ */
#define COLS    40
#define ROWS    25
#define ATTR    0x70                    /* white on black */

void mz_vfill(unsigned addr, unsigned n, unsigned char v) __naked
{
    (void)addr; (void)n; (void)v;
    __asm
        ld      hl, #2
        add     hl, sp
        ld      e, (hl)
        inc     hl
        ld      d, (hl)
        inc     hl
        ld      c, (hl)
        inc     hl
        ld      b, (hl)
        inc     hl
        ld      l, (hl)                 ; L = value
        ld      a, b
        or      c
        ret     z
        ld      a, l
        ex      de, hl                  ; HL = address, BC = count, A = value
        ld      e, a
        ld      a, i                    ; P/V = IFF2
        di
        push    af
        out     (0xE3), a               ; VRAM + I/O in
    1$: ld      (hl), e
        inc     hl
        dec     bc
        ld      a, b
        or      c
        jr      nz, 1$
        out     (0xE1), a               ; RAM back
        pop     af
        ret     po
        ei
        ret
    __endasm;
}

static void scroll(void) __naked
{
    __asm
        ld      a, i
        di
        push    af
        out     (0xE3), a
        ld      hl, #0xD000 + 40
        ld      de, #0xD000
        ld      bc, #40 * 24
        ldir
        ex      de, hl                  ; HL = the last row (DE is where the copy ended)
        ld      b, #40
    1$: ld      (hl), #0                ; display code 0 = space
        inc     hl
        djnz    1$
        out     (0xE1), a
        pop     af
        ret     po
        ei
        ret
    __endasm;
}

/* rows 0-9 of the key matrix to dst[0..9], pressed = 1.  Called from the ISR (interrupts already off). */
static void kscan(unsigned char *dst) __naked
{
    (void)dst;
    __asm
        pop     bc
        pop     hl
        push    hl
        push    bc
        out     (0xE3), a
        ld      b, #0
    1$: ld      a, b
        or      #0xF0                   ; bits 4-7 kept high (bit 7: the 556 cursor-blink reset)
        ld      (0xE000), a
        nop
        nop
        ld      a, (0xE001)
        cpl
        ld      (hl), a
        inc     hl
        inc     b
        ld      a, b
        cp      #10
        jr      nz, 1$
        out     (0xE1), a
        ret
    __endasm;
}

/* ISR: rearm the one-shot (channel 2, mode 0, count 1: the line drops now and rises at the next channel 1 pulse) */
void mz_tick(void) __naked
{
    __asm
        out     (0xE3), a
        ld      a, #0xB0                ; ch 2, LSB then MSB, mode 0
        ld      (0xE007), a
        ld      a, #1
        ld      (0xE006), a
        xor     a
        ld      (0xE006), a
        out     (0xE1), a
        ret
    __endasm;
}

/* ASCII 0x20-0x7F -> MZ display code.  Letters and digits: likely right.  The rest: PROVISIONAL. */
static const unsigned char asc2dc[96] = {
    0x00, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6B, 0x6A, 0x2F, 0x2A, 0x2E, 0x2D,   /*  !"#$%&'()*+,-./ */
    0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x4F, 0x2C, 0x51, 0x2B, 0x57, 0x49,   /* 0-9 :;<=>? */
    0x55, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,   /* @A-O */
    0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x52, 0x59, 0x54, 0x50, 0x3C,   /* P-Z [\]^_ */
    0x00, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8A, 0x8B, 0x8C, 0x8D, 0x8E, 0x8F,   /* `a-o */
    0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9A, 0xBC, 0x7D, 0x40, 0x7E, 0x00,   /* p-z {|}~ */
};

static unsigned char ccol, crow, in_esc, par[2], npar;

#define SHADOW  ((unsigned char *)0xF400)  /* the screen as ASCII, for the test harness (block 7 is not process memory) */

static void clear_from(unsigned off, unsigned n, unsigned char v)
{
    unsigned char *p = SHADOW + off;

    mz_vfill(0xD000 + off, n, v);
    while (n--) *p++ = ' ';
}

/* s: show it at the top right (VRAM only); 0: put back what the shadow holds there */
void con_status(const char *s)
{
    unsigned char i, c;

    for (i = 0; i < 6; i++) {
        c = s ? s[i] : SHADOW[34 + i];
        mz_vfill(0xD000 + 34 + i, 1, asc2dc[c - 32]);
    }
}

static void shscroll(void) __naked
{
    __asm
        ld      hl, #0xF400 + 40
        ld      de, #0xF400
        ld      bc, #40 * 24
        ldir
        ex      de, hl                  ; HL = the last row (DE is where the copy ended)
        ld      b, #40
    1$: ld      (hl), #0x20
        inc     hl
        djnz    1$
        ret
    __endasm;
}

static void newline(void)
{
    if (++crow >= ROWS) {
        crow = ROWS - 1;
        scroll();
        shscroll();
    }
}

static void screen_putc(unsigned char c)
{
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
                clear_from(0, COLS * ROWS, 0);
                ccol = crow = 0;
            } else if (c == 'K')
                clear_from(crow * COLS + ccol, COLS - ccol, 0);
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
        clear_from(crow * COLS + ccol, 1, asc2dc[c - 32]);
        SHADOW[crow * COLS + ccol] = c;
        if (++ccol >= COLS) { ccol = 0; newline(); }
    }
}

void con_putc(char c)
{
    screen_putc((unsigned char)c);
}

/* ------------------------------------------------------------------
 * keys: row r, bit b (7..0) -> kt[r * 8 + 7 - b] (the matrix as MAME's mz700 has it):
 *   row 0: _ GRAPH LIRA ALPHA - ; : CR     row 1: Y Z @ [ ] - - -     row 2: Q-X     row 3: I-P     row 4: A-H
 *   row 5: 1-8     row 6: \ ^ - Space 0 9 , .     row 7: INST DEL Up Down Right Left ? /
 *   row 8: BREAK CTRL - - - - - SHIFT    row 9: F1-F5
 *   Mapped: BREAK = Ctrl+C, DEL = backspace, arrows = ESC [ A-D, CTRL+letter = control.
 *   Letters: upper case, lower case with SHIFT, as the MZ-700 itself (and MAME's key table); ALPHA swaps the two
 *   (a lock, PROVISIONAL: on the real machine ALPHA leaves the GRAPH mode).
 * ------------------------------------------------------------------ */
static const char kt[] =
    "_\0\0\0\0;:\r" "YZ@[]\0\0\0" "QRSTUVWX" "IJKLMNOP" "ABCDEFGH"
    "12345678" "\\^- 09,." "\0\x08\0\0\0\0?/";
static const char ks[] =
    "_\0\0\0\0+*\r" "yz`{}\0\0\0" "qrstuvwx" "ijklmnop" "abcdefgh"
    "!\"#$%&'(" "|~= 0)<>" "\0\x08\0\0\0\0?/";

static unsigned char krow[10], kprev[10], klock;
#define KQ      ((volatile unsigned char *)0x7F00)   /* the key queue, 128 bytes between the kernel's end and the process blocks (always RAM) */
#define KQMASK  127
static volatile unsigned char kqh, kqt;

static void kput(unsigned char k)
{
    if (k && ((kqh + 1) & KQMASK) != kqt) { KQ[kqh] = k; kqh = (kqh + 1) & KQMASK; }
}

void kb_isr(void)
{
    unsigned char r, i, m, k, sh, ctl;

    kscan(krow);
    sh = krow[8] & 0x01;
    ctl = krow[8] & 0x40;
    if ((krow[8] & 0x80) && !(kprev[8] & 0x80)) kput(3);           /* BREAK */
    kprev[8] = krow[8];
    if ((krow[9] & 0x80) && !(kprev[9] & 0x80)) kput(27);          /* F1 = ESC (the MZ-700 has no ESC key; task #472) */
    kprev[9] = krow[9];
    for (r = 0; r < 8; r++) {
        m = (unsigned char)(krow[r] & ~kprev[r]);                   /* released -> pressed */
        kprev[r] = krow[r];
        for (i = 0; m; i++, m <<= 1) {
            if (!(m & 0x80)) continue;
            if (r == 7 && i >= 2 && i <= 5) {                       /* Up Down Right Left */
                kput(27);
                kput('[');
                kput("ABCD"[i - 2]);
                continue;
            }
            if (r == 0 && i == 3) {                                 /* ALPHA */
                klock ^= 0x20;
                continue;
            }
            k = sh ? ks[r * 8 + i] : kt[r * 8 + i];
            if ((k | 0x20) >= 'a' && (k | 0x20) <= 'z') {
                k ^= klock;
                if (ctl) k &= 0x1F;
            }
            kput(k);
        }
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
