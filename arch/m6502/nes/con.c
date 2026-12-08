/* con.c - the console's output on the NES. The characters go to a ring that the NMI puts on the screen
 * (crt0.s con_out); here are the few ANSI sequences vi needs, as on the Game Boy (arch/z80-gb/mbc3a console.c):
 *   ESC [ K         clear to the end of the line
 *   ESC [ r ; c H   the cursor (rows counted from the top of the text), ESC [ H = the first row and column
 *   ESC [ 2 J       clear the text
 * the others are dropped. They become one-byte codes for the NMI, so that a sequence is never half in the ring:
 *   0x02 clear to the end of the line, 0x80 + row, 0xA0 + column */
extern void con_out(unsigned char c);
extern volatile unsigned char con_trace;        /* every character given to the console (the test harness) */

#define CC_EOL   0x02
#define CC_ROW   0x80
#define CC_COL   0xA0
#define TXT_ROWS 28                             /* crt0.s CON_VIS, CON_COLS */
#define TXT_COLS 30

unsigned char con_esc;                          /* not 0: in a sequence (crt0.s drv_putc looks at it) */
static unsigned char esc_np, esc_n[2];
#define esc_st con_esc

static unsigned char to0(unsigned char n, unsigned char max)
{
    if (n)
        n--;
    return n < max ? n : max - 1;
}

void con_putc(char c)
{
    unsigned char ch = (unsigned char)c, r;

    con_trace = ch;
    if (esc_st == 0) {
        if (ch == 0x1B)
            esc_st = 1;
        else if (ch >= 0x20 ? ch < 0x80 : (ch == 0x08 || ch == 0x0A || ch == 0x0D))
            con_out(ch);
        return;
    }
    if (esc_st == 1) {
        esc_st = 0;
        if (ch == '[') {
            esc_st = 2;
            esc_np = 0;
            esc_n[0] = 0;
            esc_n[1] = 0;
        }
        return;
    }
    if (ch >= '0' && ch <= '9') {
        esc_n[esc_np] = esc_n[esc_np] * 10 + (ch - '0');
        return;
    }
    if (ch == ';') {
        esc_np = 1;
        return;
    }
    esc_st = 0;
    if (ch == 'H') {
        con_out(CC_ROW | to0(esc_n[0], TXT_ROWS));
        con_out(CC_COL | to0(esc_n[1], TXT_COLS));
    } else if (ch == 'K') {
        con_out(CC_EOL);
    } else if (ch == 'J') {
        for (r = 0; r < TXT_ROWS; r++) {
            con_out(CC_ROW | r);
            con_out(CC_COL);
            con_out(CC_EOL);
        }
        con_out(CC_ROW);
    }
}
