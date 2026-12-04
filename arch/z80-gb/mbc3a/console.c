#include "console.h"
#include "include/hw.h"
#include "font.h"

/* Layer 1 of the console on the Game Boy: a 20 x 18 text screen on the background layer and a soft keyboard
 * on the window layer (pad only: the d-pad moves the cursor, A types, B deletes, START is Enter, SELECT shows
 * or hides the keyboard). The layout and look are our own; the idea is the name entry screen of old RPGs.
 *
 * VRAM can only be written safely during VBlank, so con_putc() never touches it: it queues (address, tile)
 * pairs and the VBlank interrupt writes a limited number of them per frame. The background map (32 x 32) is
 * a ring of 32 text rows; scrolling only moves SCY. */

#define COLS        20
#define ROWS        18
#define KBD_ROWS    6                       /* title row + 4 character rows + 1 function row */
#define KBD_WY      (144 - KBD_ROWS * 8)
#define TILE_CURSOR 0x80                    /* a solid block: the text cursor */
#define TILE_ARROW  0x7F                    /* the soft keyboard cursor (font.h) */
#define TILE_INV    0x80                    /* char | TILE_INV = the char inverted (tiles 0xA0-0xFE, made by con_init) */

/* ---- the VRAM write queue (filled by con_putc and the keyboard, drained in VBlank) ---- */
#define VQ_N        128                     /* entries (a power of 2) */
#define VQ_PER_FRAME 40
static unsigned char vq_lo[VQ_N], vq_hi[VQ_N], vq_tile[VQ_N];
static volatile unsigned char vq_head, vq_tail;

/* ---- the input ring (characters typed on the soft keyboard) ---- */
#define RX_N        32
static unsigned char rx_buf[RX_N];
static volatile unsigned char rx_head, rx_tail;

/* ---- the text screen ---- */
static unsigned char crow, ccol, ctop;      /* cursor row in the ring (0-31), column, ring row at the top */
static volatile unsigned char scy_shadow, lcdc_shadow;
static unsigned char kbd_on;

/* ---- the soft keyboard ---- */
static const char kbd_chars[3][4][10] = {
    { "abcdefghij", "klmnopqrst", "uvwxyz./-_", "1234567890" },
    { "ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ,:;'", "1234567890" },
    { "!\"#$%&()*+", "<=>?@[\\]^`", "{|}~      ", "1234567890" },
};
static const char kbd_page_name[3][4] = { "abc", "ABC", "#@!" };
#define FN_N        4                       /* SPC  ^C  ESC  (next page) */
static const char kbd_fn_label[3][4] = { "SPC", "^C ", "ESC" };
static unsigned char kbd_page, kbd_x, kbd_y; /* kbd_y 0-3 = character rows, 4 = function row */
static unsigned char pad_prev, pad_hold, pad_dir;   /* pad_dir: the direction that repeats */

/* the key typed blinks twice inverted: inverted KF_N..7, normal 6..5, inverted 4..1, normal at 0 (frames) */
#define KF_N        10
static unsigned char kf_t, kf_row, kf_col, kf_len, kf_c[3];

static void vq_put(unsigned addr, unsigned char tile)
{
    unsigned char h;
    for (;;) {
        __asm__("di");
        h = vq_head;
        if ((unsigned char)((h + 1) & (VQ_N - 1)) != vq_tail)
            break;
        __asm__("ei");
        __asm__("halt");                    /* full: let VBlank drain it */
    }
    vq_lo[h] = (unsigned char)addr;
    vq_hi[h] = (unsigned char)(addr >> 8);
    vq_tile[h] = tile;
    vq_head = (h + 1) & (VQ_N - 1);
    __asm__("ei");
}

/* the soft keyboard (window map) is written straight into VRAM, not through the queue: it is drawn from the
 * VBlank interrupt before the queue is drained (and once by con_init). Through the queue, an arrow move was
 * dropped when the text output had filled it, and the arrow on the screen no longer showed where it was. */
static void vram_put(unsigned addr, unsigned char tile) __naked
{
    (void)addr; (void)tile;
    /* the address and the tile are loaded first, and the write is the next instruction after the wait for mode 0
     * or 1: from there the 20 cycles of mode 2 are enough. In C the write came ~21 cycles after the test and
     * sometimes fell into mode 3, where the LCD ignores it (letters of the keyboard were missing). */
    __asm
        ldhl    sp, #2
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
        push    hl
        ldhl    sp, #6
        ld      b, (hl)
        pop     hl
    1$:
        ldh     a, (#0xff41)
        and     a, #2
        jr      NZ, 1$
        ld      (hl), b
        ret
    __endasm;
}

#define BG_ADDR(row, col)   (VRAM_BGMAP + ((unsigned)(row) << 5) + (col))
#define WIN_ADDR(row, col)  (VRAM_WINMAP + ((unsigned)(row) << 5) + (col))

static unsigned char visible_rows(void)
{
    return kbd_on ? ROWS - KBD_ROWS : ROWS;
}

static void keep_cursor_visible(void)
{
    unsigned char v = visible_rows();
    if ((unsigned char)((crow - ctop) & 31) >= v)
        ctop = (crow - v + 1) & 31;
    scy_shadow = ctop << 3;
}

static void newline(void)
{
    unsigned char i;
    crow = (crow + 1) & 31;
    for (i = 0; i < COLS; i++)
        vq_put(BG_ADDR(crow, i), ' ');
    keep_cursor_visible();
}

static unsigned char last_ch;             /* the last character put (under the cursor at the end of a line) */
volatile unsigned char con_trace;         /* every character given to the console is written here: the tests on
                                           * MAME read the transcript with a write tap (tools/run.py) */

/* A few ANSI sequences for vi: ESC [ K (clear to the end of the line), ESC [ r ; c H (the cursor, rows counted from the
 * top of the screen that is shown), ESC [ 2 J (clear the screen that is shown); the others are dropped. */
static unsigned char esc_st, esc_np, esc_n0, esc_n1;

static void esc_final(unsigned char f)
{
    unsigned char i, v;
    if (f == 'H') {
        v = visible_rows();
        if (esc_n0) esc_n0--;
        if (esc_n1) esc_n1--;
        if (esc_n0 >= v) esc_n0 = v - 1;
        crow = (ctop + esc_n0) & 31;
        ccol = esc_n1 >= COLS ? COLS - 1 : esc_n1;
    } else if (f == 'K') {
        for (i = ccol; i < COLS; i++)
            vq_put(BG_ADDR(crow, i), ' ');
    } else if (f == 'J') {
        unsigned char r, c;
        v = visible_rows();
        for (r = 0; r < v; r++)
            for (c = 0; c < COLS; c++)
                vq_put(BG_ADDR((ctop + r) & 31, c), ' ');
    }
}

void con_putc(char c)
{
    unsigned char ch = (unsigned char)c;
    con_trace = ch;
    if (esc_st == 1) {
        if (ch == '[') { esc_st = 2; esc_np = 0; esc_n0 = 0; esc_n1 = 0; }
        else esc_st = 0;
        return;
    }
    if (esc_st == 2) {
        if (ch >= '0' && ch <= '9') {
            if (esc_np) esc_n1 = esc_n1 * 10 + (ch - '0');
            else esc_n0 = esc_n0 * 10 + (ch - '0');
        } else if (ch == ';') {
            esc_np = 1;
        } else {
            esc_st = 0;
            esc_final(ch);
        }
        return;
    }
    if (ch == 0x1B) {
        esc_st = 1;
        return;
    }
    if (ch == '\r') {
        ccol = 0;
    } else if (ch == '\n') {
        newline();
    } else if (ch == 0x08) {
        if (ccol)
            ccol--;
    } else if (ch >= 0x20 && ch < 0x7F) {
        if (ccol >= COLS) {                 /* wrap */
            ccol = 0;
            newline();
        }
        vq_put(BG_ADDR(crow, ccol), ch);
        ccol++;
        last_ch = ch;
    }
}

int con_rx_ready(void)
{
    return rx_head != rx_tail;
}

unsigned char con_getc(void)
{
    unsigned char c, col = ccol < COLS ? ccol : COLS - 1;
    vq_put(BG_ADDR(crow, col), TILE_CURSOR);
    while (rx_head == rx_tail)
        __asm__("halt");
    c = rx_buf[rx_tail];
    rx_tail = (rx_tail + 1) & (RX_N - 1);
    /* at the end of a full line the cursor sat on its last character: put that back */
    vq_put(BG_ADDR(crow, col), ccol < COLS ? ' ' : last_ch);
    return c;
}

/* ---- soft keyboard (runs in the VBlank interrupt) ---- */

static void rx_push(unsigned char c)
{
    unsigned char h = rx_head;
    if ((unsigned char)((h + 1) & (RX_N - 1)) == rx_tail)
        return;
    rx_buf[h] = c;
    rx_head = (h + 1) & (RX_N - 1);
}

/* column of the arrow for the current key */
static unsigned char kbd_col(unsigned char x, unsigned char y)
{
    return y < 4 ? x << 1 : x * 5;
}

static void kbd_draw_page(void)
{
    unsigned char y, x;
    const char *n = kbd_page_name[kbd_page];
    for (y = 0; y < 4; y++)
        for (x = 0; x < 10; x++)
            vram_put(WIN_ADDR(y + 1, (x << 1) + 1), kbd_chars[kbd_page][y][x]);
    /* the last function key shows the page it switches to */
    n = kbd_page_name[kbd_page == 2 ? 0 : kbd_page + 1];
    for (x = 0; x < 3; x++)
        vram_put(WIN_ADDR(5, 16 + x), n[x]);
    n = kbd_page_name[kbd_page];
    for (x = 0; x < 3; x++)
        vram_put(WIN_ADDR(0, 15 + x), n[x]);
}

static void kbd_arrow(unsigned char on)
{
    vram_put(WIN_ADDR(kbd_y + 1, kbd_col(kbd_x, kbd_y)), on ? TILE_ARROW : ' ');
}

static void kf_draw(unsigned char inv)
{
    unsigned char k;
    for (k = 0; k < kf_len; k++)
        vram_put(WIN_ADDR(kf_row, kf_col + k), inv ? (kf_c[k] | TILE_INV) : kf_c[k]);
}

static void kf_tick(void)
{
    if (!kf_t)
        return;
    kf_t--;
    if (kf_t == 6 || kf_t == 0)
        kf_draw(0);
    else if (kf_t == 4)
        kf_draw(1);
}

static void kf_start(unsigned char row, unsigned char col, const char *c, unsigned char len)
{
    unsigned char k;
    if (kf_t) {                             /* the last one is put back first */
        kf_t = 0;
        kf_draw(0);
    }
    kf_row = row;
    kf_col = col;
    kf_len = len;
    for (k = 0; k < len; k++)
        kf_c[k] = c[k];
    kf_t = KF_N;
    kf_draw(1);
}

static void kbd_key(void)
{
    if (kbd_y < 4) {
        const char *c = &kbd_chars[kbd_page][kbd_y][kbd_x];
        if (*c != ' ') {
            rx_push(*c);
            kf_start(kbd_y + 1, (kbd_x << 1) + 1, c, 1);
        }
        return;
    }
    if (kf_t) {                             /* before the page may be drawn again */
        kf_t = 0;
        kf_draw(0);
    }
    if (kbd_x == 0) {
        rx_push(' ');
    } else if (kbd_x == 1) {
        rx_push(0x03);
    } else if (kbd_x == 2) {
        rx_push(0x1B);
    } else {
        kbd_page = kbd_page == 2 ? 0 : kbd_page + 1;
        kbd_draw_page();
        kf_start(5, 16, kbd_page_name[kbd_page == 2 ? 0 : kbd_page + 1], 3);
        return;
    }
    kf_start(5, kbd_x * 5 + 1, kbd_fn_label[kbd_x], 3);
}

/* Between the 10 keys of a row and the 4 function keys: the function key under the column (on the screen key x is
 * at column 2x+1, function key i at columns 5i..5i+3), and back to the column the arrow came from if the
 * function key was not changed, else to the first key under it. Before, both ways were scaled (x*2/5, x*5/2), so
 * down and up again landed on another column (h -> ESC -> 6). */
static const unsigned char fn_under[10] = { 0, 0, 1, 1, 1, 2, 2, 3, 3, 3 };
static const unsigned char fn_first[4] = { 0, 2, 5, 7 };
static unsigned char kbd_lx;                /* the column the arrow had before it went to the function keys */

static void kbd_to_fn(void)
{
    kbd_lx = kbd_x;
    kbd_x = fn_under[kbd_x];
    kbd_y = 4;
}

static void kbd_from_fn(unsigned char row)
{
    kbd_x = (fn_under[kbd_lx] == kbd_x) ? kbd_lx : fn_first[kbd_x];
    kbd_y = row;
}

/* repeat = 1 while a direction is held (auto-repeat): stop at the edge instead of wrapping around, so the arrow
 * does not run on to the other side; a fresh press at the edge wraps */
static void kbd_move(unsigned char p, unsigned char repeat)
{
    if (repeat) {
        unsigned char w = kbd_y < 4 ? 10 : FN_N;
        if (((p & PAD_RIGHT) && kbd_x == w - 1) || ((p & PAD_LEFT) && kbd_x == 0) ||
            ((p & PAD_UP) && kbd_y == 0) || ((p & PAD_DOWN) && kbd_y == 4))
            return;
    }
    kbd_arrow(0);
    if (p & PAD_RIGHT) {
        if (++kbd_x >= (kbd_y < 4 ? 10 : FN_N)) kbd_x = 0;
    } else if (p & PAD_LEFT) {
        if (kbd_x == 0) kbd_x = (kbd_y < 4 ? 10 : FN_N);
        kbd_x--;
    } else if (p & PAD_DOWN) {
        if (kbd_y == 3)
            kbd_to_fn();
        else if (kbd_y == 4)
            kbd_from_fn(0);
        else
            kbd_y++;
    } else if (p & PAD_UP) {
        if (kbd_y == 0)
            kbd_to_fn();
        else if (kbd_y == 4)
            kbd_from_fn(3);
        else
            kbd_y--;
    }
    kbd_arrow(1);
}

static unsigned char read_pad(void)
{
    unsigned char d, b;
    P1 = 0x20;
    d = P1; d = P1;
    P1 = 0x10;
    b = P1; b = P1; b = P1; b = P1;
    P1 = 0x30;
    return (unsigned char)(~((d & 0x0F) | (b << 4)));
}

#define REPEAT_DELAY 30                     /* frames held before the repeat (0.5 s): a firm press is one move */
#define REPEAT_RATE  6                      /* then every 6 frames (10 per second) */

static void pad_poll(void)
{
    unsigned char p = read_pad();
    unsigned char edge = p & ~pad_prev;
    unsigned char dir = p & 0x0F;
    pad_prev = p;

    kf_tick();
    if (edge & PAD_SELECT) {
        kbd_on = !kbd_on;
        lcdc_shadow = kbd_on ? (lcdc_shadow | LCDC_WIN_ON) : (lcdc_shadow & ~LCDC_WIN_ON);
        keep_cursor_visible();
    }
    if (edge & PAD_START)
        rx_push('\r');
    if (!kbd_on)
        return;
    if (edge & PAD_B)
        rx_push(0x08);
    if (edge & PAD_A)
        kbd_key();
    /* move by the direction pressed last, and repeat only that one while it is held: with two directions down
     * (left pressed before right was let go) the fixed order of kbd_move would pick right */
    if (edge & 0x0F) {
        pad_dir = edge & 0x0F;
        pad_dir &= (unsigned char)-pad_dir;     /* one bit, if two came in the same frame */
        kbd_move(pad_dir, 0);
        pad_hold = 0;
    } else if (dir & pad_dir) {
        if (++pad_hold >= REPEAT_DELAY) {
            kbd_move(pad_dir, 1);
            pad_hold = REPEAT_DELAY - REPEAT_RATE;
        }
    }
}

volatile unsigned frame_count;

/* Write up to VQ_PER_FRAME queued tiles. VRAM is locked while the LCD draws (STAT mode 3), so each write
 * first waits for mode 0 or 1; from there at least the 20 cycles of mode 2 remain before the lock. */
static void vq_drain(void) __naked
{
    __asm
        ld      a, (_vq_tail)
        ld      e, a
        ld      d, #VQ_PER_FRAME
    00001$:
        ld      a, (_vq_head)
        cp      a, e
        jr      Z, 00009$
        ld      c, e
        ld      b, #0
        ld      hl, #_vq_tile
        add     hl, bc
        ld      a, (hl)
        push    af
        ld      hl, #_vq_hi
        add     hl, bc
        ld      a, (hl)
        ld      hl, #_vq_lo
        add     hl, bc
        ld      l, (hl)
        ld      h, a
    00002$:
        ld      a, (#0xFF41)
        and     a, #2
        jr      NZ, 00002$
        pop     af
        ld      (hl), a
        ld      a, e
        inc     a
        and     a, #(VQ_N - 1)
        ld      e, a
        dec     d
        jr      NZ, 00001$
    00009$:
        ld      a, e
        ld      (_vq_tail), a
        ret
    __endasm;
}

void vblank_isr(void) __interrupt
{
    SCY = scy_shadow;
    LCDC = lcdc_shadow;
    pad_poll();                             /* first: its writes go straight into VRAM while this is VBlank */
    vq_drain();
    frame_count++;
}

void con_init(void)
{
    unsigned i;
    unsigned char *p;

    while (LY < 144)                        /* the LCD may only be turned off in VBlank */
        ;
    LCDC = 0;
    p = (unsigned char *)(VRAM_TILES + 0x20 * 16);
    for (i = 0; i < sizeof font_tiles; i++)
        *p++ = font_tiles[i];
    for (i = 0; i < 16; i++)                /* tile 0x80: the text cursor */
        *p++ = 0xFF;
    p = (unsigned char *)(VRAM_TILES + (0x20 | TILE_INV) * 16);
    for (i = 0; i < 95 * 16; i++)           /* tiles 0xA0-0xFE: 0x20-0x7E inverted (the key typed blinks) */
        *p++ = ~font_tiles[i];
    p = (unsigned char *)VRAM_BGMAP;
    for (i = 0; i < 2048; i++)              /* both maps */
        *p++ = ' ';
    /* the soft keyboard frame: row 0 = a rule and the page name, row 5 = the function keys */
    p = (unsigned char *)VRAM_WINMAP;
    for (i = 0; i < COLS; i++)
        p[i] = '-';
    for (i = 0; i < 3; i++) {
        p[5 * 32 + i * 5 + 1] = kbd_fn_label[i][0];
        p[5 * 32 + i * 5 + 2] = kbd_fn_label[i][1];
        p[5 * 32 + i * 5 + 3] = kbd_fn_label[i][2];
    }
    BGP = 0xE4;
    SCX = 0;
    SCY = 0;
    WX = 7;
    WY = KBD_WY;
    kbd_on = 1;
    kbd_draw_page();                        /* while the LCD is still off: VRAM is free */
    kbd_arrow(1);
    lcdc_shadow = LCDC_ON | LCDC_WIN_9C00 | LCDC_WIN_ON | LCDC_TILE_8000 | LCDC_BG_ON;
    LCDC = lcdc_shadow;
    /* the interrupts (VBlank and the timer) are enabled by crt0.s and kernel_init */
}
