/* stdio.h for the commands on the Game Boy (arch/z80-gb): the declarations of tzcc's tizix.h, which the
 * coreutils in user/ are written against. FILE and size_t are tzcc keywords there, so they are typedefs here.
 * The calls go to the DRIVER in the kernel through drv_tbl (gbtramp.s); a few helpers are in gbrt.c. */
#ifndef _GB_STDIO_H
#define _GB_STDIO_H
typedef void FILE;
#ifndef _SIZE_T_DEFINED
#define _SIZE_T_DEFINED
typedef unsigned int size_t;
#endif
#include "../../../../../tzcc/include/tizix.h"
extern unsigned int getticks(void);
extern unsigned long time_get(void);
extern void time_set(unsigned long sec);
void con_raw(unsigned char on);
#endif
