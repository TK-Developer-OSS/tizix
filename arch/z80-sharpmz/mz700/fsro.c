/* fsro.c - the FatFs write calls for a read-only volume (the tape).  FatFs is built with FF_FS_READONLY = 1 here,
 * which drops these functions; the kernel still calls them (redirection, mkdir, rm, logging, df), so they fail
 * with "write protected" instead. */
#include "ff.h"

FRESULT f_write(FIL *fp, const void *buff, UINT btw, UINT *bw)
{
    (void)fp; (void)buff; (void)btw;
    *bw = 0;
    return FR_WRITE_PROTECTED;
}
FRESULT f_sync(FIL *fp) { (void)fp; return FR_WRITE_PROTECTED; }
FRESULT f_mkdir(const TCHAR *path) { (void)path; return FR_WRITE_PROTECTED; }
FRESULT f_unlink(const TCHAR *path) { (void)path; return FR_WRITE_PROTECTED; }
FRESULT f_rename(const TCHAR *o, const TCHAR *n) { (void)o; (void)n; return FR_WRITE_PROTECTED; }
FRESULT f_getfree(const TCHAR *path, DWORD *nclst, FATFS **fatfs)
{
    (void)path; (void)fatfs;
    *nclst = 0;
    return FR_WRITE_PROTECTED;
}
