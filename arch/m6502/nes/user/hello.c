/* hello.c - the first command of the NES port: shows that a command is loaded, runs and ends */
#include "stdio.h"

int main(int argc, char **argv)
{
    int i;

    putchar('A');
    putchar('B');
    puts("puts ok");
    printf("hello from bank, argc=%d\n", argc);
    for (i = 0; i < argc; i++)
        puts(argv[i]);
    return 0;
}
