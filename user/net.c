/* user/net.c - the network daemon of z80-z80pack: `net &`.  Commands talk to it through the shared words and rings KW_NET*
 *   (src/kmem.h, user/netcli.c); it talks to a Hayes modem on cpmsim's client socket #1 (ports 50 / 51).
 *   The modem is python/cpmsim.py, which `make run` starts together with cpmsim.
 *
 *     connect   ATDT host:port  ->  CONNECT ..., then every byte is data; NO CARRIER when it failed
 *     close     a pause, +++, a pause, ATH
 *     the peer has closed: the modem says NO CARRIER in the middle of the data.  Bytes that could be its beginning are held
 *     back until the next one, or a moment of silence, decides.
 *
 *   To stop it: kill.  To repair the link: start it again, it hangs up and sets everything to its first state.
 *   No writable static data in a command (iy_reg), and a string literal only as an argument. */
#include "stdio.h"
#include "kmem.h"

__sfr __at 50 NETSTAT;                  /* bit 0: a byte waits, bit 1: ready to send */
__sfr __at 51 NETDATA;

extern unsigned int getticks(void);

#define NB(a)  (*(volatile unsigned char *)(a))

#define NC_LEN    12                    /* "\r\nNO CARRIER" */
#define T_GUARD   25                    /* ticks (10ms) of silence around +++; the modem is set to 0.2 s */
#define T_DIAL    480                   /* net_connect() gives up after 500 */

static unsigned char nc_char(const char *pat, unsigned char i)
{
    return (unsigned char)pat[i];
}

static void m_putc(unsigned char c)
{
    unsigned int t0 = getticks();

    while (!(NETSTAT & 2))
        if ((unsigned)(getticks() - t0) > 100) return;      /* no modem */
    NETDATA = c;
}

static void m_puts(const char *s)
{
    while (*s) m_putc((unsigned char)*s++);
}

/* wait that long and throw away what comes */
static void pause(unsigned int ticks)
{
    unsigned int t0 = getticks();
    unsigned char c;

    while ((unsigned)(getticks() - t0) < ticks)
        if (NETSTAT & 1) c = NETDATA;
}

/* the first letter of the modem's next answer: OK, CONNECT, NO CARRIER, BUSY, ERROR; 0 = none in that time */
static unsigned char answer(unsigned int ticks)
{
    unsigned int t0 = getticks();
    unsigned char c, first = 0;

    while ((unsigned)(getticks() - t0) < ticks) {
        if (!(NETSTAT & 1)) continue;
        c = NETDATA;
        if (c == '\r') continue;
        if (c != '\n') { if (first == 0) first = c; continue; }
        if (first == 'O' || first == 'C' || first == 'N' || first == 'B' || first == 'E') return first;
        first = 0;
    }
    return 0;
}

static unsigned char hangup(void)
{
    pause(T_GUARD);
    m_puts("+++");
    pause(T_GUARD);
    m_puts("\rATH\r");                  /* the first \r ends what the modem may have taken for a command */
    return answer(100);
}

static void to_ring(unsigned char c)
{
    unsigned char h = NB(KW_NETRXH);

    NB(KW_NETRXBUF + h) = c;
    h++;
    if (h >= KW_NETBUF_SIZE) h = 0;
    NB(KW_NETRXH) = h;
}

/* give up on the n held bytes: they were data */
static void unhold(unsigned char n)
{
    unsigned char i;

    for (i = 0; i < n; i++) to_ring(nc_char("\r\nNO CARRIER", i));
}

static void dial(void)
{
    unsigned int t0 = getticks();
    unsigned char i, c;

    c = 0;
    if (!(NETSTAT & 2)) goto done;                  /* no modem */
    m_puts("\r");
    pause(2);
    NB(KW_NETRXH) = 0; NB(KW_NETRXT) = 0;
    NB(KW_NETTXH) = 0; NB(KW_NETTXT) = 0;
    m_puts("ATDT");
    for (i = 0; i < KW_NETHOST_MAX; i++) {
        c = NB(KW_NETHOST + i);
        if (c == 0) break;
        m_putc(c);
    }
    m_puts("\r");
    c = answer(1500);
    if ((unsigned)(getticks() - t0) > T_DIAL) {     /* too late: the caller has gone */
        if (c != 'N') hangup();
        return;
    }
done:
    if (c == 'C') { NB(KW_NETSTATE) = NETSTATE_CONNECTED; return; }
    NB(KW_NETSTATE) = NETSTATE_ERROR;               /* net_connect() clears it; the caller may be gone, though */
    t0 = getticks();
    while (NB(KW_NETSTATE) == NETSTATE_ERROR)
        if ((unsigned)(getticks() - t0) > 50) NB(KW_NETSTATE) = NETSTATE_IDLE;
}

int main(int argc, char **argv)
{
    unsigned char h, t, c, held;
    unsigned int t0;

    (void)argc;
    (void)argv;

    NB(KW_NETCMD)   = NETCMD_NONE;
    NB(KW_NETSTATE) = NETSTATE_IDLE;
    NB(KW_NETRXH) = 0; NB(KW_NETRXT) = 0;
    NB(KW_NETTXH) = 0; NB(KW_NETTXT) = 0;
    held = 0;
    t0 = 0;

    if (!(NETSTAT & 2) || hangup() == 0) puts("net: no modem (start cpmsim with `make run`)");
    else {
        m_puts("ATS12=10\r");
        answer(100);
    }

    for (;;) {
        if (NB(KW_NETSTATE) != NETSTATE_CONNECTED) {
            if (NETSTAT & 1) c = NETDATA;           /* the rest of the last connection */
            if (NB(KW_NETCMD) == NETCMD_CONNECT) {
                NB(KW_NETCMD) = NETCMD_NONE;
                held = 0;
                dial();
            }
            continue;
        }

        /* modem -> ring, while there is room for a byte and the held ones; what does not fit waits in the socket */
        h = NB(KW_NETRXH);
        t = NB(KW_NETRXT);
        c = (h >= t) ? h - t : h + KW_NETBUF_SIZE - t;
        if (c < KW_NETBUF_SIZE - NC_LEN - 1) {
            if (NETSTAT & 1) {
                c = NETDATA;
                t0 = getticks();
                if (c != nc_char("\r\nNO CARRIER", held)) { unhold(held); held = 0; }
                if (c == nc_char("\r\nNO CARRIER", held)) held++;
                else to_ring(c);
                if (held == NC_LEN) {
                    NB(KW_NETSTATE) = NETSTATE_IDLE;
                    continue;
                }
            } else if (held && (unsigned)(getticks() - t0) > 5) {
                unhold(held);
                held = 0;
            }
        }

        /* ring -> modem */
        t = NB(KW_NETTXT);
        if (t != NB(KW_NETTXH)) {
            if (NETSTAT & 2) {
                NETDATA = NB(KW_NETTXBUF + t);
                t++;
                if (t >= KW_NETBUF_SIZE) t = 0;
                NB(KW_NETTXT) = t;
            }
        } else if (NB(KW_NETCMD) == NETCMD_CLOSE) {
            NB(KW_NETCMD) = NETCMD_NONE;
            NB(KW_NETSTATE) = NETSTATE_IDLE;        /* the caller may go on; its next connect waits for this hangup */
            hangup();
        }
    }
    return 0;
}
