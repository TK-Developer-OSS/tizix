/* user/ifconfig.c - ネットワークインタフェースの表示(#109)。
 *   値はカーネルに聞く(user/netcli.h の net_info、syscall 41)。設定の変更はしない
 *   (固定 IP は /etc/wifi の ip= / mask= / gw= / dns=、起動時に読まれる)。
 *   gcc 系アーキ(TZ_SYSCALL)だけ。z80 は net.bin + ESP-AT の側にインタフェースがある。
 *
 *   使い方: ifconfig
 */
#if defined(__SDCC)
/* ---- the Z80 ports ---- */
#include "stdio.h"
#include "string.h"
#include "kmem.h"

#define NB(a)  (*(volatile unsigned char *)(a))

#if defined(ARCH_Z80BOARD)
/* The interface is the ESP-WROOM-02's: ask it over the net daemon (NETCMD_ATCMD, as wifi.c does) and show the text
 * between the quotes of its answers. */
extern unsigned int getticks(void);

static unsigned char ask(const char *cmd)
{
    unsigned int t0;
    unsigned char h, t, c, col, on;
    char tag[8];

    if (NB(KW_NETSTATE) != NETSTATE_IDLE) { puts("ifconfig: the link is busy (a connection is open)"); return 1; }
    h = NB(KW_NETTXH);
    NB(KW_NETTXT) = h;
    while (*cmd) {
        NB(KW_NETTXBUF + h) = (unsigned char)*cmd++;
        h++;
        if (h >= KW_NETBUF_SIZE) h = 0;
        NB(KW_NETTXH) = h;
    }
    NB(KW_NETCMD) = NETCMD_ATCMD;
    t0 = getticks();
    col = 0;
    on = 0;
    tag[0] = 0;
    for (;;) {
        t = NB(KW_NETRXT);
        if (t == NB(KW_NETRXH)) {
            if (NB(KW_NETCMD) != NETCMD_ATCMD) break;
            if ((unsigned int)(getticks() - t0) > 700) { puts("ifconfig: no answer (is `net &` running?)"); return 1; }
            continue;
        }
        c = NB(KW_NETRXBUF + t);
        t++;
        if (t >= KW_NETBUF_SIZE) t = 0;
        NB(KW_NETRXT) = t;
        if (c == '\n' || c == '\r') { if (on) putchar('\n'); on = 0; col = 0; continue; }
        if (c == '"') {                 /* +CIPSTA:gateway:"192.168.4.1" -> gateway 192.168.4.1 */
            if (!on) { tag[col < 7 ? col : 7] = 0; printf("      %s ", tag); }
            on = 1;
            continue;
        }
        if (on) { putchar(c); continue; }
        if (c == ':' || c == ',') { if (col > 0 && tag[0] != '+') continue; col = 0; continue; }
        if (col < 7) { tag[col] = (char)c; col++; }
    }
    return 0;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    puts("wl0:  ESP-WROOM-02 (ESP-AT), TCP");
    if (ask("AT+CIPSTA?") != 0) return 1;
    return ask("AT+CIFSR");
}
#else
/* The link is a modem on the simulator's client socket: the host does TCP/IP, so there is no address to show. */
int main(int argc, char **argv)
{
    unsigned char st;
    (void)argc;
    (void)argv;

    puts("modem0: Hayes modem on the simulator's client socket (the addresses are the host's)");
    st = NB(KW_NETSTATE);
    if (st == NETSTATE_CONNECTED) puts("       state: connected (see netstat)");
    else puts("       state: idle");
    return 0;
}
#endif
#else
#include "stdio.h"
#include "netcli.h"

static void pr_ip(unsigned long a)
{
        printf("%u.%u.%u.%u", (unsigned)(a & 0xFF), (unsigned)((a >> 8) & 0xFF),
               (unsigned)((a >> 16) & 0xFF), (unsigned)((a >> 24) & 0xFF));
}

static void pr_hex2(unsigned v)
{
        const char *d = "0123456789abcdef";
        putchar(d[(v >> 4) & 0xF]);
        putchar(d[v & 0xF]);
}

int main(int argc, char **argv)
{
        unsigned long fl = net_info(NI_FLAGS), hi, lo;
        (void)argc;
        (void)argv;

        if (!(fl & 1)) {
                printf("ifconfig: no network interface (WiFi off, or no ip= in /etc/wifi)\n");
                return 1;
        }
        printf("wl0: flags=<UP%s%s>  mtu %u\n", (fl & 2) ? ",RUNNING" : "", (fl & 4) ? ",DHCP" : "",
               (unsigned)net_info(NI_MTU));
        printf("        inet ");
        pr_ip(net_info(NI_ADDR));
        printf("  netmask ");
        pr_ip(net_info(NI_MASK));
        printf("  gateway ");
        pr_ip(net_info(NI_GW));
        printf("\n        dns ");
        pr_ip(net_info(NI_DNS));
        printf("\n        ether ");
        hi = net_info(NI_MACHI);
        lo = net_info(NI_MACLO);
        pr_hex2((unsigned)(hi >> 8)); putchar(':');
        pr_hex2((unsigned)hi);        putchar(':');
        pr_hex2((unsigned)(lo >> 24)); putchar(':');
        pr_hex2((unsigned)(lo >> 16)); putchar(':');
        pr_hex2((unsigned)(lo >> 8));  putchar(':');
        pr_hex2((unsigned)lo);
        printf("\n        RX packets %u  TX packets %u\n",
               (unsigned)net_info(NI_RXPKT), (unsigned)net_info(NI_TXPKT));
        return 0;
}
#endif
