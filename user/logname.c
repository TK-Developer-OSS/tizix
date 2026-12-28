/* user/logname.c - logname: tizix has one user (see id.c) */
#include "stdio.h"

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    puts("root");
    return 0;
}
