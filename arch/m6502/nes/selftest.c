/* selftest.c - a test of the kernel without a shell (make SELFTEST=1): file operations after the mount, so that
 * every overlay is used (tools/ovl.py, overlays.txt), one from inside another too. The test harness reads the
 * console and then the disk image. */
#include "ff.h"
#include "io.h"
#include "fatcmd.h"

static FIL st_f;
static FILINFO st_fi;
static FATFS *st_fs;
static DWORD st_free;
static UINT st_n;

void nes_selftest(void)
{
    unsigned char r;

    r = f_mkdir("/t1");
    kprintf("mkdir %u\n", (unsigned)r);
    r = f_open(&st_f, "/t1/a.txt", FA_WRITE | FA_CREATE_ALWAYS);
    kprintf("open %u\n", (unsigned)r);
    r = f_write(&st_f, "hello nes\n", 10, &st_n);
    kprintf("write %u %u\n", (unsigned)r, st_n);
    r = f_lseek(&st_f, 6);
    kprintf("lseek %u\n", (unsigned)r);
    r = f_write(&st_f, "NES", 3, &st_n);
    kprintf("write %u %u\n", (unsigned)r, st_n);
    r = f_close(&st_f);
    kprintf("close %u\n", (unsigned)r);
    r = f_rename("/t1/a.txt", "/t1/b.txt");
    kprintf("rename %u\n", (unsigned)r);
    r = f_stat("/t1/b.txt", &st_fi);
    kprintf("stat %u size %u\n", (unsigned)r, (unsigned)st_fi.fsize);
    r = f_unlink("/root");
    kprintf("unlink %u\n", (unsigned)r);
    r = f_getfree("", &st_free, &st_fs);
    kprintf("getfree %u %u\n", (unsigned)r, (unsigned)st_free);
    klog_write("selftest done");
    kprintf("selftest done\n");
}
