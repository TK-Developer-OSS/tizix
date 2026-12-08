/* gate.c - the entries of the kernel a command calls on the NES (the names u_*; the command's headers map the
 * usual names to them, user/inc/).
 *
 * A command runs in its own bank of the cartridge RAM, at 0x6000. The kernel's bank (0) is at the same address:
 * its work area is there and FatFs runs from there (the overlay slot). So the kernel never sees a command's
 * memory. The rule of this file:
 *   - a function here is entered with the command's bank mapped
 *   - what the kernel has to read (a path, the bytes to write) is copied into bank 0 first, what it gives back
 *     is copied out afterwards, through nes_bridge (in the console's RAM, seen with any bank mapped)
 *   - KIN() maps the kernel's bank, KOUT() the command's again; the kernel is only called between the two
 * Parameters and results that are plain values pass as they are (SDCC keeps them in the console's RAM).
 * printf / puts are the DRIVER's own (user/driver.c): they read the command's memory and give every character
 * to drv_putc below. */
#include "ff.h"
#include "kmem.h"
#include "io.h"
#include "builtin.h"
#include "fatcmd.h"
#include "kexec.h"
#include "kernel.h"

extern void nes_map(unsigned char blk);
extern volatile unsigned char io_shadow;         /* crt0.s: what the latch holds; bit0-1 = the bank mapped */

#define KIN()   nes_map(0)
#define KOUT()  nes_map(*(volatile unsigned char *)KW_CURRENT)
#define GS1     ((char *)KW_GSTR1)
#define GS2     ((char *)KW_GSTR2)
#define GS3     ((char *)KW_GSTR3)

unsigned char nes_bridge[NES_BRIDGE];

/* the DRIVER (user/driver.c) */
extern void *drv_fopen(const char *path, const char *mode);
extern int   drv_fclose(void *fp);
extern int   drv_fread(void *ptr, unsigned int size, unsigned int nmemb, void *fp);
extern int   drv_fwrite(const void *ptr, unsigned int size, unsigned int nmemb, void *fp);
extern char *drv_fgets(char *s, int size, void *fp);
extern int   drv_fseek(void *fp, long offset, int whence);
extern long  drv_ftell(void *fp);
extern int   drv_feof(void *fp);
extern int   drv_ferror(void *fp);
extern int   drv_fflush(void *fp);
extern int   drv_fgetc(void *fp);
extern int   drv_fputc(int c, void *fp);
extern int   drv_kbhit(void);
extern int   drv_getc_timeout(int ticks);
extern void  drv_conraw(unsigned char on);

/* ---- through the bridge ---- */

/* n bytes of the command's memory into bank 0 */
static void b_in(char *kdst, const char *usrc, unsigned n)
{
    unsigned char i, m;

    while (n) {
        m = n > NES_BRIDGE ? NES_BRIDGE : (unsigned char)n;
        for (i = 0; i < m; i++)
            nes_bridge[i] = usrc[i];
        KIN();
        for (i = 0; i < m; i++)
            kdst[i] = nes_bridge[i];
        KOUT();
        kdst += m; usrc += m; n -= m;
    }
}

/* n bytes of bank 0 into the command's memory */
static void b_out(char *udst, const char *ksrc, unsigned n)
{
    unsigned char i, m;

    while (n) {
        m = n > NES_BRIDGE ? NES_BRIDGE : (unsigned char)n;
        KIN();
        for (i = 0; i < m; i++)
            nes_bridge[i] = ksrc[i];
        KOUT();
        for (i = 0; i < m; i++)
            udst[i] = nes_bridge[i];
        udst += m; ksrc += m; n -= m;
    }
}

/* a string of the command into bank 0, at most max bytes with its end; ntok > 1: that many strings in a row
 * (the arguments of a command, "tok0\0tok1\0...") */
static void s_in(char *kdst, const char *usrc, unsigned max, unsigned char ntok)
{
    unsigned char i, m, c;

    if (!usrc || !ntok) {
        KIN(); kdst[0] = 0; KOUT();
        return;
    }
    for (;;) {
        for (m = 0; m < NES_BRIDGE && max > 1; ) {
            c = *usrc++;
            nes_bridge[m++] = c;
            max--;
            if (!c && --ntok == 0)
                break;
        }
        KIN();
        for (i = 0; i < m; i++)
            kdst[i] = nes_bridge[i];
        kdst += m;
        if (!ntok || max <= 1) {
            *kdst = 0;
            KOUT();
            return;
        }
        KOUT();
    }
}

/* a string of bank 0 into the command's memory, at most max bytes with its end */
static void s_out(char *udst, const char *ksrc, unsigned char max)
{
    unsigned char n;

    KIN();
    for (n = 0; ksrc[n] && n < max - 1; n++)
        ;
    KOUT();
    b_out(udst, ksrc, n);
    udst[n] = 0;
}

/* ---- the console ---- */

extern unsigned char redir_on;                   /* io.c: "> file" */
extern void con_putc(char c);

/* the DRIVER's character out / in: called with any bank mapped, which is mapped again afterwards.
 * Out (drv_putc is crt0.s: a printable character to the screen goes into the ring there; the rest comes here):
 * when it goes to the screen the character goes into the console's ring here, which is in
 * the console's RAM: no bank is changed and kputchar is not called (as kputchar does, \n is preceded by \r). */
int drv_putc_c(int c)
{
    unsigned char was;

    if (!redir_on && ((volatile unsigned char *)KW_OUTROUTE)[*(volatile unsigned char *)KW_CURRENT] == ROUTE_CONSOLE) {
        if ((char)c == '\n')
            con_putc('\r');
        con_putc((char)c);
        return c;
    }
    was = io_shadow & 3;

    KIN();
    kputchar(c);
    nes_map(was);
    return c;
}

int drv_getc(void)
{
    unsigned char was = io_shadow & 3;
    int c;

    KIN();
    c = kgetchar();
    nes_map(was);
    return c;
}

int u_kbhit(void)
{
    int r;
    KIN(); r = drv_kbhit(); KOUT();
    return r;
}

int u_getc_timeout(int ticks)
{
    int r;
    KIN(); r = drv_getc_timeout(ticks); KOUT();
    return r;
}

void u_con_raw(unsigned char on)
{
    KIN(); drv_conraw(on); KOUT();
}

int u_kcon_break(void)
{
    int r;
    KIN(); r = con_break(); KOUT();
    return r;
}

unsigned int u_getticks(void)
{
    unsigned int r;
    KIN(); r = getticks(); KOUT();
    return r;
}

/* ---- files ---- */

void *u_fopen(const char *path, const char *mode)
{
    void *r;

    s_in(GS1, path, 128, 1);
    s_in(GS3, mode, 8, 1);
    KIN(); r = drv_fopen(GS1, GS3); KOUT();
    return r;
}

int u_fclose(void *fp)
{
    int r;
    KIN(); r = drv_fclose(fp); KOUT();
    return r;
}

/* bytes, not elements: the commands read and write with size 1 or nmemb 1. The bytes pass through GS2 (240
 * bytes of bank 0), so that FatFs is called once for up to 240 bytes and not for every 32 of the bridge: each
 * call of f_read / f_write reads overlays from the CHR ROM, which is what a write costs here. */
#define GS2_N 240

unsigned int u_fread(void *ptr, unsigned int size, unsigned int nmemb, void *fp)
{
    unsigned n = size * nmemb, done = 0;
    unsigned char m;
    int r;
    char *p = (char *)ptr;

    while (done < n) {
        m = (n - done) > GS2_N ? GS2_N : (unsigned char)(n - done);
        KIN(); r = drv_fread(GS2, 1, m, fp); KOUT();
        if (r <= 0)
            break;
        b_out(p, GS2, (unsigned)r);
        p += r;
        done += (unsigned)r;
        if ((unsigned char)r < m)
            break;
    }
    return size == 1 ? done : done / size;
}

unsigned int u_fwrite(const void *ptr, unsigned int size, unsigned int nmemb, void *fp)
{
    unsigned n = size * nmemb, done = 0;
    unsigned char m;
    int r;
    const char *p = (const char *)ptr;

    while (done < n) {
        m = (n - done) > GS2_N ? GS2_N : (unsigned char)(n - done);
        b_in(GS2, p, m);
        KIN(); r = drv_fwrite(GS2, 1, m, fp); KOUT();
        if (r <= 0)
            break;
        p += r;
        done += (unsigned)r;
        if ((unsigned char)r < m)
            break;
    }
    return size == 1 ? done : done / size;
}

/* a line: the kernel reads it into GS1 (at most 128 bytes with its end) */
char *u_fgets(char *s, int size, void *fp)
{
    char *r;

    if (size > 128)
        size = 128;
    KIN(); r = drv_fgets(GS1, size, fp); KOUT();
    if (!r)
        return 0;
    s_out(s, GS1, (unsigned char)size);
    return s;
}

int u_fseek(void *fp, long offset, int whence)
{
    int r;
    KIN(); r = drv_fseek(fp, offset, whence); KOUT();
    return r;
}

long u_ftell(void *fp)
{
    long r;
    KIN(); r = drv_ftell(fp); KOUT();
    return r;
}

int u_feof(void *fp)
{
    int r;
    KIN(); r = drv_feof(fp); KOUT();
    return r;
}

int u_ferror(void *fp)
{
    int r;
    KIN(); r = drv_ferror(fp); KOUT();
    return r;
}

int u_fflush(void *fp)
{
    int r;
    KIN(); r = drv_fflush(fp); KOUT();
    return r;
}

int u_fgetc(void *fp)
{
    int r;
    KIN(); r = drv_fgetc(fp); KOUT();
    return r;
}

int u_fputc(int c, void *fp)
{
    int r;
    KIN(); r = drv_fputc(c, fp); KOUT();
    return r;
}

int u_fputs(const char *s, void *fp)
{
    unsigned n;

    for (n = 0; s[n]; n++)
        ;
    u_fwrite(s, 1, n, fp);
    return 0;
}

unsigned long u_kfs_df(unsigned sel)
{
    unsigned long r;
    KIN(); r = kfs_df(sel); KOUT();
    return r;
}

unsigned long u_time_get(void)
{
    unsigned long r;
    KIN(); r = time_get(); KOUT();
    return r;
}

void u_time_set(unsigned long sec)
{
    KIN(); time_set(sec); KOUT();
}

void u_proc_block(void)
{
    KIN(); proc_block(); KOUT();
}

void u_proc_wake(unsigned char blk)
{
    KIN(); proc_wake(blk); KOUT();
}

int u_unlink(const char *path)
{
    int r;
    s_in(GS1, path, 128, 1);
    KIN(); r = kfs_unlink(GS1); KOUT();
    return r;
}

int u_mkdir(const char *path)
{
    int r;
    s_in(GS1, path, 128, 1);
    KIN(); r = kfs_mkdir(GS1); KOUT();
    return r;
}

int u_rename(const char *src, const char *dst)
{
    int r;
    s_in(GS1, src, 128, 1);
    s_in(GS3, dst, 128, 1);
    KIN(); r = kfs_rename(GS1, GS3); KOUT();
    return r;
}

int u_opendir(const char *path)
{
    int r;
    s_in(GS1, path, 128, 1);
    KIN(); r = kdir_open(GS1); KOUT();
    return r;
}

/* name: 13 bytes */
int u_readdir(char *name)
{
    int r;
    KIN(); r = kdir_read(GS1); KOUT();
    if (r)
        s_out(name, GS1, 13);
    return r;
}

void u_closedir(void)
{
    KIN(); kdir_close(); KOUT();
}

unsigned long u_readdir_size(void)
{
    unsigned long r;
    KIN(); r = kdir_size(); KOUT();
    return r;
}

void u_klog(const char *msg)
{
    s_in(GS2, msg, 240, 1);
    KIN(); klog_write(GS2); KOUT();
}

/* ---- the shell's (user/shvec.h) ---- */

unsigned char u_kexec_argv(const char *fname, const char *argpack, unsigned char argc)
{
    unsigned char r;

    s_in(GS1, fname, 128, 1);
    s_in(GS2, argpack, 240, argc);
    KIN(); r = kexec_argv(GS1, GS2, argc); KOUT();
    return r;
}

unsigned char u_krun_wait(const char *fname, const char *argpack, unsigned char argc)
{
    unsigned char r;

    s_in(GS1, fname, 128, 1);
    s_in(GS2, argpack, 240, argc);
    KIN(); r = krun_wait(GS1, GS2, argc); KOUT();
    return r;
}

int u_builtin_is(const char *cmd)
{
    int r;
    s_in(GS1, cmd, 128, 1);
    KIN(); r = builtin_is(GS1); KOUT();
    return r;
}

int u_builtin_try(const char *cmd, const char *arg)
{
    int r;
    s_in(GS1, cmd, 128, 1);
    s_in(GS2, arg, 240, 1);
    KIN(); r = builtin_try(GS1, GS2); KOUT();
    return r;
}

int u_redir_begin(const char *fname, unsigned char append)
{
    int r;
    s_in(GS1, fname, 128, 1);
    KIN(); r = redir_begin(GS1, append); KOUT();
    return r;
}

void u_redir_end(void)
{
    KIN(); redir_end(); KOUT();
}

int u_in_begin(const char *fname)
{
    int r;
    s_in(GS1, fname, 128, 1);
    KIN(); r = in_begin(GS1); KOUT();
    return r;
}

void u_in_end(void)
{
    KIN(); in_end(); KOUT();
}

int u_kchdir(const char *path)
{
    int r;
    s_in(GS1, path, 128, 1);
    KIN(); r = kchdir(GS1); KOUT();
    return r;
}

void u_kgetcwd(char *out)
{
    KIN(); kgetcwd(GS1); KOUT();
    s_out(out, GS1, KW_CWD_MAX);
}

/* a | b: not on this port yet (src/pipe.c). 1 = cannot start, which the shell reports. */
unsigned char u_krun_pipe(const char *ln, const char *lp, unsigned char lc,
                          const char *rn, const char *rp, unsigned char rc)
{
    (void)ln; (void)lp; (void)lc; (void)rn; (void)rp; (void)rc;
    return 1;
}

/* the tail of a pipe (user/tail.c): 0 = not from a pipe, tail reads the shell's temporary file */
unsigned char u_pipe_tail(unsigned want)
{
    (void)want;
    return 0;
}
