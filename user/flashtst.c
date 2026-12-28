/* user/flashtest.c - Game Boy: erase a 64KB sector of the cartridge flash and program 4 bytes into it (flash.s).
 * The test sector is in the part of the chip beyond the ROM image (bank 96). Prints the return codes: 0 = done. */
#include "stdio.h"

unsigned gb_flash(unsigned op, unsigned bank, unsigned off, char *src, unsigned n);

static char ft_d[4];

int main(void)
{
    unsigned ft_r;

    ft_d[0] = 'T';
    ft_d[1] = 'Z';
    ft_d[2] = '!';
    ft_d[3] = 0;
    ft_r = gb_flash(1, 96, 0, 0, 0);
    prs("erase rc=");
    prnum(ft_r);
    putchar('\n');
    ft_r = gb_flash(0, 96, 0, ft_d, 4);
    prs("prog rc=");
    prnum(ft_r);
    putchar('\n');
    return 0;
}
