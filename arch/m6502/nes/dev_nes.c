/* dev_nes.c - the device layer of src/dev.c for the NES: no devices yet (src/dev.c does not compile for the
 * 6502 with SDCC 4.5.0: its tables of function pointers are refused). The DRIVER (user/driver.c) asks kdev_open
 * for every file it opens: 0 = an ordinary file. */
#include "dev.h"

const struct dev *dev_lookup(const char *name)
{
    (void)name;
    return 0;
}

unsigned char kdev_kind(unsigned char vtype)
{
    (void)vtype;
    return 0;
}

int kdev_open(const char *abspath, unsigned char fd)
{
    (void)abspath; (void)fd;
    return 0;
}

int kdev_stream(unsigned char kind, unsigned char op, void *buf, unsigned count, unsigned char fd)
{
    (void)kind; (void)op; (void)buf; (void)count; (void)fd;
    return -1;
}

int kdev_seek(unsigned char kind, long off, unsigned char fd)
{
    (void)kind; (void)off; (void)fd;
    return -1;
}

long kdev_tell(unsigned char fd)
{
    (void)fd;
    return -1;
}
