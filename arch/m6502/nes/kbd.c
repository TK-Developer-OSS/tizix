/* kbd.c - the keys of the NES: a soft keyboard worked with the pad, as on the Game Boy (arch/z80-gb/mbc3a
 * console.c: the same pages, keys and moves).
 *   d-pad: move the arrow, A: type the key, B: backspace, START: Enter, SELECT: hide / show the keyboard
 *   (it is shown from the start)
 *   pages abc / ABC / #@! (the last function key goes to the next one), and SPC, ^C, ESC
 * On the screen it is the second name table, in the last 6 rows while it is on (crt0.s): a rule with the page's
 * name, 4 rows of keys, the row of the function keys. The arrow is a sprite, so moving it writes nothing to the
 * name table. The NMI reads the pad every frame and keeps the presses in a ring (crt0.s); they are worked
 * here when the kernel asks for a key (con_rx_ready), so a press is not lost while the kernel is busy. */
#include "kmem.h"

/* crt0.s: the NMI reads the pad */
extern volatile unsigned char pad_now, pad_ev_head, pad_ev_tail;
extern unsigned char pad_ev[16];
extern void ppu_job(unsigned addr, unsigned char n);
extern unsigned char ppu_job_buf[32];
extern volatile unsigned char kbd_on;
extern unsigned char kbd_spr[20];
extern volatile unsigned char kbd_kf;                      /* frames the key typed still blinks (the NMI counts) */

#define PAD_A       0x80
#define PAD_B       0x40
#define PAD_SELECT  0x20
#define PAD_START   0x10
#define PAD_UP      0x08
#define PAD_DOWN    0x04
#define PAD_LEFT    0x02
#define PAD_RIGHT   0x01
#define PAD_DIRS    0x0F

#define KBD_LEFT    1                       /* crt0.s CON_LEFT: the first column used */
#define KBD_COLS    30
/* a key every KEY_PITCH columns, the arrow in the column before it: 10 keys fill the 30 columns. The 4 function
 * keys are under every other key, from the second one (b, d, f, h): two keys wide each, one key free at both ends. */
#define KEY_PITCH   3
#define KEY_COL(x)  ((x) * KEY_PITCH)
#define FN_PITCH    (2 * KEY_PITCH)
#define FN_OFF      KEY_PITCH
#define FN_COL(x)   (FN_OFF + (x) * FN_PITCH)
#define ROW_RULE    0                       /* rows of the name table: the rule, the keys 1..4, the function keys */
#define ROW_KEYS    1
#define ROW_FN      5
#define KBD_LINE    184                     /* crt0.s: the first line of the keyboard on the screen */
#define SPR_Y(row)  (KBD_LINE + (row) * 8 - 1)
#define TILE_MARK   0x01                    /* crt0.s: a full tile, a tile with its last line only */
#define TILE_LINE   0x02
#define KF_N        10                      /* the key typed blinks twice (crt0.s): on KF_N..7, off 6..5, on 4..1 */
#define NT1(row, col)  (0x2400u + (unsigned)(row) * 32u + (col))
#define REPEAT_DELAY 30                     /* frames before a held direction repeats, then between two repeats */
#define REPEAT_RATE  6

static const char kbd_chars[3][4][10] = {
    { "abcdefghij", "klmnopqrst", "uvwxyz./-_", "1234567890" },
    { "ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ,:;'", "1234567890" },
    { "!\"#$%&()*+", "<=>?@[\\]^`", "{|}~      ", "1234567890" },
};
static const char kbd_page_name[3][4] = { "abc", "ABC", "#@!" };
#define FN_N        4                       /* SPC  ^C  ESC  (next page) */
static const char kbd_fn_label[3][4] = { "SPC", "^C ", "ESC" };
/* between the 10 keys of a row and the 4 function keys: the function key under a column, and the first key
 * over a function key */
static const unsigned char fn_under[10] = { 0, 0, 0, 1, 1, 2, 2, 3, 3, 3 };
static const unsigned char fn_first[4] = { 1, 3, 5, 7 };

static unsigned char kbd_page, kbd_x, kbd_y;    /* kbd_y 0-3 = the rows of keys, 4 = the function keys */
static unsigned char kbd_lx;                    /* the column the arrow had before it went to the function keys */
static unsigned char kbd_drawn;
static unsigned char pad_dir, pad_hold, pad_tick;
static unsigned char kf_row, kf_col, kf_len;            /* the key that blinks */

/* the keys typed and not yet read (not static: the test harness, tools/run.lua, puts keys here) */
#define RX_RING 8
unsigned char kbd_rx_buf[RX_RING];
volatile unsigned char kbd_rx_head, kbd_rx_tail;
#define rx_buf  kbd_rx_buf
#define rx_head kbd_rx_head
#define rx_tail kbd_rx_tail

static void rx_push(unsigned char c)
{
    unsigned char n = (rx_head + 1) & (RX_RING - 1);

    if (n != rx_tail) {
        rx_buf[rx_head] = c;
        rx_head = n;
    }
}

static void row_clear(void)
{
    unsigned char i;

    for (i = 0; i < KBD_COLS; i++)
        ppu_job_buf[i] = ' ';
}

/* the rows that change with the page: the keys, the function keys, the rule */
static void kbd_draw(void)
{
    unsigned char x, y;
    const char *n;

    for (y = 0; y < 4; y++) {
        row_clear();
        for (x = 0; x < 10; x++)
            ppu_job_buf[KEY_COL(x) + 1] = kbd_chars[kbd_page][y][x];
        ppu_job(NT1(ROW_KEYS + y, KBD_LEFT), KBD_COLS);
    }
    row_clear();
    for (y = 0; y < 3; y++)
        for (x = 0; x < 3; x++)
            ppu_job_buf[FN_COL(y) + 1 + x] = kbd_fn_label[y][x];
    n = kbd_page_name[kbd_page == 2 ? 0 : kbd_page + 1];    /* the last function key shows the page it goes to */
    for (x = 0; x < 3; x++)
        ppu_job_buf[FN_COL(3) + 1 + x] = n[x];
    ppu_job(NT1(ROW_FN, KBD_LEFT), KBD_COLS);
    for (x = 0; x < KBD_COLS; x++)
        ppu_job_buf[x] = '-';
    n = kbd_page_name[kbd_page];
    for (x = 0; x < 3; x++)
        ppu_job_buf[22 + x] = n[x];
    ppu_job(NT1(ROW_RULE, KBD_LEFT), KBD_COLS);
    kbd_drawn = 1;
}

/* the sprites: 0 a line of dots at the end of the row above the keyboard (where it meets the marks of the text's
 * name table the IRQ goes on with the keyboard), 1 the arrow left of the key, 2-4 a block behind the key typed
 * while it blinks */
static void kbd_sprites(void)
{
    unsigned char k, *q, col = kbd_y < 4 ? KEY_COL(kbd_x) : FN_COL(kbd_x);

    kbd_spr[0] = KBD_LINE - 2 - 8;              /* its last line is the line before the last one of the text */
    kbd_spr[1] = TILE_LINE;
    kbd_spr[2] = 0;
    kbd_spr[3] = 248;
    kbd_spr[4] = SPR_Y(ROW_KEYS + kbd_y);
    kbd_spr[5] = '>';
    kbd_spr[6] = 0;
    kbd_spr[7] = (KBD_LEFT + col) * 8;
    q = kbd_spr + 8;
    for (k = 0; k < 3; k++) {
        q[0] = k < kf_len ? SPR_Y(kf_row) : 0xFF;     /* the NMI takes them off while the blink is off */
        q[1] = TILE_MARK;
        q[2] = 0x21;                            /* behind the character, the second palette */
        q[3] = (KBD_LEFT + kf_col + k) * 8;
        q += 4;
    }
}

static void kf_start(unsigned char row, unsigned char col, unsigned char len)
{
    kf_row = row;
    kf_col = col;
    kf_len = len;
    kbd_kf = KF_N;
}

static void kbd_key(void)
{
    char c;

    if (kbd_y < 4) {
        c = kbd_chars[kbd_page][kbd_y][kbd_x];
        if (c != ' ') {
            rx_push(c);
            kf_start(ROW_KEYS + kbd_y, KEY_COL(kbd_x) + 1, 1);
        }
        return;
    }
    if (kbd_x == 0)
        rx_push(' ');
    else if (kbd_x == 1)
        rx_push(0x03);
    else if (kbd_x == 2)
        rx_push(0x1B);
    else {
        kbd_page = kbd_page == 2 ? 0 : kbd_page + 1;
        kbd_draw();
    }
    kf_start(ROW_FN, FN_COL(kbd_x) + 1, 3);
}

/* repeat: a held direction stops at the edge instead of going round */
static void kbd_move(unsigned char p, unsigned char repeat)
{
    unsigned char w = kbd_y < 4 ? 10 : FN_N;

    if (repeat && (((p & PAD_RIGHT) && kbd_x == w - 1) || ((p & PAD_LEFT) && kbd_x == 0) ||
                   ((p & PAD_UP) && kbd_y == 0) || ((p & PAD_DOWN) && kbd_y == 4)))
        return;
    if (p & PAD_RIGHT) {
        if (++kbd_x >= w) kbd_x = 0;
    } else if (p & PAD_LEFT) {
        if (kbd_x == 0) kbd_x = w;
        kbd_x--;
    } else if (p & (PAD_DOWN | PAD_UP)) {
        if (kbd_y == 4) {                       /* back to the column it came from, if the function key is the same */
            kbd_x = (fn_under[kbd_lx] == kbd_x) ? kbd_lx : fn_first[kbd_x];
            kbd_y = (p & PAD_DOWN) ? 0 : 3;
        } else if (kbd_y == ((p & PAD_DOWN) ? 3 : 0)) {
            kbd_lx = kbd_x;
            kbd_x = fn_under[kbd_x];
            kbd_y = 4;
        } else if (p & PAD_DOWN)
            kbd_y++;
        else
            kbd_y--;
    }
}

/* one press: the buttons that went down in the same frame */
static void pad_press(unsigned char edge)
{
    if (edge & PAD_SELECT)
        kbd_on = !kbd_on;
    if (edge & PAD_START)
        rx_push('\r');
    if (!kbd_on)
        return;
    if (edge & PAD_B)
        rx_push(0x08);
    if (edge & PAD_A)
        kbd_key();
    /* move by the direction pressed last, and repeat only that one while it is held */
    if (edge & PAD_DIRS) {
        pad_dir = edge & PAD_DIRS;
        pad_dir &= (unsigned char)-pad_dir;     /* one bit, if two came in the same frame */
        kbd_move(pad_dir, 0);
        pad_hold = 0;
    }
}

/* crt0.s, before the kernel starts: the keyboard is shown from the start, so that the overlays of the boot are
 * read with it as well (crt0.s OVL_BIG: they are read in its rows) */
void kbd_start(void)
{
    kbd_draw();
    kbd_on = 1;
    kbd_sprites();
}

static void pad_poll(void)
{
    unsigned char dt, got = 0, t = *(volatile unsigned char *)KW_TICKS;

    if (t == pad_tick)
        return;                                 /* this frame is done */
    dt = t - pad_tick;                          /* frames since the last time */
    pad_tick = t;
    if (!kbd_drawn) {                           /* shown from the start; SELECT hides it */
        kbd_draw();
        kbd_on = 1;
    }
    while (pad_ev_tail != pad_ev_head) {
        pad_press(pad_ev[pad_ev_tail]);
        pad_ev_tail = (pad_ev_tail + 1) & 15;
        got = 1;
    }
    if (!(pad_now & pad_dir))
        pad_dir = 0;
    else if (!got && kbd_on) {
        pad_hold += dt;
        if (pad_hold >= REPEAT_DELAY) {
            kbd_move(pad_dir, 1);
            pad_hold = REPEAT_DELAY - REPEAT_RATE;
        }
    }
    kbd_sprites();
}

/* the console's input for the kernel (src/io.c) */
int con_rx_ready(void)
{
    pad_poll();
    return rx_head != rx_tail;
}

int con_getc(void)
{
    unsigned char c;

    while (!con_rx_ready())
        ;
    c = rx_buf[rx_tail];
    rx_tail = (rx_tail + 1) & (RX_RING - 1);
    return c;
}
