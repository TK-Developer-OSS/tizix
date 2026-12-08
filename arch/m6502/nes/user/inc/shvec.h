/* shvec.h for the shell of the NES (arch/m6502/nes/user/inc, before user/ on the include path): what user/sh.c
 * asks of the kernel, as direct calls into the ROM (gate.c). */
#ifndef _SHVEC_H
#define _SHVEC_H
#include "stdio.h"

unsigned char u_kexec_argv(const char *fname, const char *argpack, unsigned char argc);
int  u_builtin_try(const char *cmd, const char *arg);
int  u_builtin_is(const char *cmd);
int  u_redir_begin(const char *fname, unsigned char append);
void u_redir_end(void);
int  u_in_begin(const char *fname);
void u_in_end(void);
unsigned char u_krun_pipe(const char *ln, const char *lp, unsigned char lc,
                          const char *rn, const char *rp, unsigned char rc);
int  u_kchdir(const char *path);
void u_kgetcwd(char *out);
int  u_kcon_break(void);

#define kexec_argv(f, p, c)   u_kexec_argv((f), (p), (c))
#define builtin_try(c, a)     u_builtin_try((c), (a))
#define builtin_is(c)         u_builtin_is((c))
#define redir_begin(f, ap)    u_redir_begin((f), (unsigned char)(ap))
#define redir_end()           u_redir_end()
#define in_begin(f)           u_in_begin((f))
#define in_end()              u_in_end()
#define krun_pipe(ln,lp,lc,rn,rp,rc) \
        u_krun_pipe((ln), (lp), (unsigned char)(lc), (rn), (rp), (unsigned char)(rc))
#define kchdir(p)             u_kchdir((p))
#define kgetcwd(o)            u_kgetcwd((o))
#define kcon_break()          u_kcon_break()

/* The task table and the output routes are in the console's RAM (src/kmem.h KW_PIDTAB, KW_OUTROUTE): the shell
 * reads and writes them as on z80. Its own state is in its own bank (on z80 it is in the kernel's work area,
 * which a command cannot see here): shmem.c, the size of the z80 area (KW_SHSTATE .. KW_CWD). */
#define SH_PID(n)             (((volatile unsigned char *)0x0780)[n])
#define SH_KILL(n)            (((volatile unsigned char *)0x0780)[n] = 0)
#define SH_ROUTE(n, r)        (((volatile unsigned char *)0x0799)[n] = (r))
#define SH_STATE_SIZE         0x220
extern unsigned char sh_state_mem[SH_STATE_SIZE];
#define SH_STATE              sh_state_mem

#endif
