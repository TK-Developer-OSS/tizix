/* user/route.c - route: the routes, i.e. the network of the one interface and its gateway (the kernel's TCP/IP stack; gcc ports) */
#include "stdio.h"
#include "netcli.h"

int main(int argc, char **argv)
{
    unsigned long mask, addr;
    (void)argc;
    (void)argv;

    if (!(net_info(NI_FLAGS) & 1)) { puts("route: no network interface"); return 1; }
    addr = net_info(NI_ADDR);
    mask = net_info(NI_MASK);
    puts("Destination      Gateway          Genmask          Iface");
    prs("0.0.0.0          ");
    net_pr_ip(net_info(NI_GW));
    puts("      0.0.0.0          wl0");
    net_pr_ip(addr & mask);
    prs("      0.0.0.0          ");
    net_pr_ip(mask);
    puts("    wl0");
    return 0;
}
