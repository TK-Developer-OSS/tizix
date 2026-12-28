/* user/host.c - host: names to addresses.  Z80 ports: user/dnscli.h (DNS over TCP, any record type).
 *   gcc ports: the resolver of the TCP/IP stack in the kernel, so A records only (as dig.c). */
#if defined(__SDCC)
#define DNS_HOST
#include "dnscli.h"
#else
#include "stdio.h"
#include "netcli.h"

int main(int argc, char **argv)
{
    unsigned long addr, ms;

    if (argc < 1) { puts("usage: host NAME"); return 1; }
    if (net_resolve(argv[0], &addr, &ms) != 0) {
        prs(argv[0]);
        puts(" not found (NXDOMAIN, timeout, or no network)");
        return 1;
    }
    prs(argv[0]);
    prs(" has address ");
    net_pr_ip(addr);
    putchar('\n');
    return 0;
}
#endif
