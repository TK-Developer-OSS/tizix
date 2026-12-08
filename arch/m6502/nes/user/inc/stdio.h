/* stdio.h for the commands of the NES (arch/m6502/nes/user/inc, before user/ on the include path).
 * The declarations are those of tzcc's tizix.h, which the commands in user/ are written against (FILE and size_t
 * are tzcc keywords there, so they are typedefs here). The functions are in the ROM and called directly (their
 * addresses: ksyms.s, made from the kernel's map), under the names below:
 *   drv_*  the DRIVER (user/driver.c): it runs with the command's bank mapped
 *   u_*    gate.c: what passes memory between the command and the kernel
 *   the rest (prs, prnum, ctype, ...) is rt.c, under its own names */
#ifndef _NES_STDIO_H
#define _NES_STDIO_H
typedef void FILE;
#ifndef _SIZE_T_DEFINED
#define _SIZE_T_DEFINED
typedef unsigned int size_t;
#endif

#define printf        drv_printf
#define puts          drv_puts
#define putchar       drv_putc
#define putc          drv_putc
#define getchar       drv_getc
#define kbhit         u_kbhit
#define pipe_tail     u_pipe_tail
#define getc_timeout  u_getc_timeout
#define fopen         u_fopen
#define fclose        u_fclose
#define fread         u_fread
#define fwrite        u_fwrite
#define fputs         u_fputs
#define fgets         u_fgets
#define fgetc         u_fgetc
#define fputc         u_fputc
#define fseek         u_fseek
#define ftell         u_ftell
#define feof          u_feof
#define ferror        u_ferror
#define fflush        u_fflush
#define proc_block    u_proc_block
#define proc_wake     u_proc_wake
#define opendir       u_opendir
#define readdir       u_readdir
#define closedir      u_closedir
#define readdir_size  u_readdir_size
#define mkdir         u_mkdir
#define unlink        u_unlink
#define rename        u_rename
#define klog          u_klog
#define kfs_df        u_kfs_df
#define krun_wait     u_krun_wait
#define getticks      u_getticks
#define time_get      u_time_get
#define time_set      u_time_set
#define con_raw       u_con_raw

#include "../../../../../tzcc/include/tizix.h"
extern unsigned int getticks(void);
extern unsigned long time_get(void);
extern void time_set(unsigned long sec);
void con_raw(unsigned char on);
#endif
