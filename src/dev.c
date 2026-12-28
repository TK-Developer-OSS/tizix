/* dev.c - /dev 実体。
 *
 *   2 つの流儀が同居している。理由も含めて明記しておく:
 *
 *   (A) 旧: struct dev_ops(関数ポインタ表)+ dev_lookup(name)。
 *       vfs_init が vnode->data に dev_lookup の結果を貼り、
 *       **arch/x86-ia16/sysfile.c がそれを経由して open/read/write する**。
 *       x86 側は現にこれで動いているので残す。
 *
 *   (B) 新(#32、z80pack): 関数ポインタを使わない kdev_* 直接呼び。
 *       Z80 側で関数ポインタを避けるのは本プロジェクトの掟(src/io.c 参照。
 *       間接呼び出しがユーザープロセスの iy=base を壊す恐れがある)。
 *       種別は vtree のノード type(VT_DEV_*)で持ち、switch で振り分ける。
 *       粒度は 512B セクタ固定 ── 生ブロックデバイスにバイト単位の窓を
 *       付けるとカーネルに 512B のバウンスバッファが要る。読み手は dd
 *       だけなので bs=512 を前提にした方が安い。
 *
 *   z80-z80pack / z80-tkboard では (A) の fda エントリは撤去した。旧 arch/z80-z80pack/
 *   dev_fda.c は dev_ops 前提で、しかも pdrv を無視して常に drive B を
 *   読んでいた ── 名前は fda なのに実体は B、かつ誰からも呼ばれていなかった。
 *   z80-tkboard の旧 arch/z80-tkboard/dev_fda.c も同じ理由で削除済み(#32 の
 *   z80-tkboard キャッチアップ)。
 */
#include "dev.h"
#include "kmem.h"       /* FS_ENTER / FS_LEAVE */
#include "vfs.h"
#include <string.h>

/* ---- (A) 旧 dev_ops 表(x86 / z80-tkboard が使う) ---- */

static int null_open(const char *path, int flags) { (void)path; (void)flags; return 0; }
static int null_read(int fd, void *buf, unsigned n) { (void)fd; (void)buf; (void)n; return 0; } /* EOF */
static int null_write(int fd, const void *buf, unsigned n) { (void)fd; (void)buf; return (int)n; }
static int null_close(int fd) { (void)fd; return 0; }
static int null_ioctl(int fd, unsigned cmd, unsigned arg) { (void)fd; (void)cmd; (void)arg; return 0; }

static const struct dev_ops null_ops = {
    null_open, null_read, null_write, null_close, null_ioctl
};

#if defined(PLAT_GPIODEV)
/* /dev/gpio, /dev/gpio/N(PLAT_GPIODEV)。open は pin を返し(GPIO_ALL=一覧)、sysfile が
 * 開いている枠の番号を (slot << 16) で足して read / write / close に渡す。
 * 読みは 1 回分の文字列を、読み手の大きさに合わせて続きから返し、終わったら EOF(cat が回る。
 * 外部コマンドの cat は小分けに読むので、一覧が途中で切れないよう位置を覚えておく)。
 * 書きは 1 write = 1 命令。 */
#include "gpiodev.h"
#define GPIO_NSLOT 6
#define GPIO_RDMAX 768          /* 一覧(esp32-s3 は 43 ピン x 13 字ほど)が入る大きさ */
static unsigned short gpio_roff[GPIO_NSLOT];

static int gpio_open(const char *path, int flags)
{
    const char *c = path, *last = path;
    int p;
    (void)flags;
    for (; *c; c++)
        if (*c == '/') last = c + 1;
    p = gpio_name_to_pin(last);
    if (p < 0)
        return -1;
    return p;
}
static int gpio_rd(int fd, void *buf, unsigned n)
{
    char tmp[GPIO_RDMAX];
    unsigned slot = (unsigned)fd >> 16, pin = (unsigned)fd & 0xFFFF, len, i;
    if (slot >= GPIO_NSLOT)
        return 0;
    len = (unsigned)gpio_read(pin, tmp, sizeof tmp);
    if (gpio_roff[slot] >= len)
        return 0;
    len -= gpio_roff[slot];
    if (len > n) len = n;
    for (i = 0; i < len; i++) ((char *)buf)[i] = tmp[gpio_roff[slot] + i];
    gpio_roff[slot] += (unsigned short)len;
    return (int)len;
}
static int gpio_wr(int fd, const void *buf, unsigned n)
{
    char line[40], out[64];
    unsigned pin = (unsigned)fd & 0xFFFF, i;
    if (n >= sizeof line) return -1;
    for (i = 0; i < n; i++) line[i] = ((const char *)buf)[i];
    line[n] = 0;
    return gpio_exec(pin == GPIO_ALL ? -1 : (int)pin, line, out, sizeof out) ? -1 : (int)n;
}
static int gpio_cl(int fd)
{
    unsigned slot = (unsigned)fd >> 16;
    if (slot < GPIO_NSLOT) gpio_roff[slot] = 0;
    return 0;
}
static const struct dev_ops gpio_ops = {
    gpio_open, gpio_rd, gpio_wr, gpio_cl, null_ioctl
};
#endif

#if defined(PLAT_DEVD)
/* /dev/rgb (#419).  The kernel does not touch the LED: the line written is
 * checked (3 or 4 numbers, R G B 0..255) and handed to the driver process
 * (esp32d) by mailbox, which makes the WS2812 pulses.  The writer sleeps in
 * mb_call until the reply, so the request and reply buffers stay on its stack. */
#include "mbox.h"
#include "io.h"
static void rgb_msg(char *out, unsigned max, const char *s)
{
    unsigned i = 0;
    while (s[i] && i + 1 < max) { out[i] = s[i]; i++; }
    out[i] = 0;
}
int rgb_exec(const char *line, char *out, unsigned max)
{
    char req[40], rep[80];
    struct mbcall m;
    unsigned n = 0, w = 0, i, v;
    const char *s = line;
    long r;

    for (i = 0; i < 4; i++) req[n++] = "rgb"[i];        /* "rgb\0" */
    for (;;) {
        while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
        if (!*s) break;
        if (++w > 4) break;
        v = 0;
        i = 0;
        while (*s >= '0' && *s <= '9' && n < sizeof req - 1) {
            v = v * 10 + (unsigned)(*s - '0');
            if (v > 999) v = 999;
            req[n++] = *s++;
            i++;
        }
        if (!i || (*s && *s != ' ' && *s != '\t' && *s != '\r' && *s != '\n')) { w = 9; break; }
        if (w <= 3 && v > 255) {
            rgb_msg(out, max, "rgb: R G B must be 0..255");
            return 1;
        }
        req[n++] = 0;
    }
    if (w < 3 || w > 4) {
        rgb_msg(out, max, "usage: echo R G B [PIN] > /dev/rgb (0..255)");
        return 1;
    }
    m.name = PLAT_DEVD; m.req = req; m.reqlen = n; m.rep = rep; m.repmax = sizeof rep;
    r = mb_call(&m);
    if (r < 1) {
        rgb_msg(out, max, "rgb: " PLAT_DEVD " is not running (/etc/rc, or " PLAT_DEVD " &)");
        return 1;
    }
    for (i = 1; i < (unsigned)r && i < max; i++)
        out[i - 1] = (rep[i] == '\n' && i + 1 == (unsigned)r) ? 0 : rep[i];
    out[i - 1] = 0;
    return rep[0];
}
static int rgb_open(const char *path, int flags) { (void)path; (void)flags; return 0; }
static int rgb_wr(int fd, const void *buf, unsigned n)
{
    char line[40], out[80];
    unsigned i;
    (void)fd;
    if (n >= sizeof line) return -1;
    for (i = 0; i < n; i++) line[i] = ((const char *)buf)[i];
    line[n] = 0;
    if (rgb_exec(line, out, sizeof out)) {
        kprintf("%s\n", out);
        return -1;
    }
    return (int)n;
}
static const struct dev_ops rgb_ops = {
    rgb_open, null_read, rgb_wr, null_close, null_ioctl
};
#endif

#if !defined(ARCH_X86_IA16)
/* x86-ia16 以外は (B) を使う。dev_ops 版の fda は持たず、(A) の表は null だけ
 * (#32 で z80-z80pack / z80-tkboard が (B) へ移行。m68k-mega 以降のポートも同じ)。 */
static const struct dev dev_tbl[] = {
    { "null", &null_ops },
#if defined(PLAT_GPIODEV)
    { "gpio", &gpio_ops },
#endif
#if defined(PLAT_DEVD)
    { "rgb", &rgb_ops },
#endif
    { 0, 0 }
};
#else
extern const struct dev_ops fda_ops;      /* arch/<arch>/dev_fda.c */
static const struct dev dev_tbl[] = {
    { "null", &null_ops },
    { "fda", &fda_ops },
    { 0, 0 }
};
#endif

const struct dev *dev_lookup(const char *name)
{
    const struct dev *d = dev_tbl;
    while (d->name) {
        if (strcmp(d->name, name) == 0) return d;
        d++;
    }
    return 0;
}

/* ---- (B) 生ブロックデバイス直接呼び (#32。x86-ia16 以外の全アーキ) ---- */
#if !defined(ARCH_X86_IA16)

/* arch 提供: drive を明示して 512B セクタ 1 本を転送。
 *   z80pack: 0 = cpmsim drive A, 1 = the FAT volume (drive I).
 *   z80-tkboard / m68k-mega: SD カード 1 枚のみなので drive は無視(arch/z80-tkboard/sdcard.s,
 *   arch/m68k-mega/diskio.c
 *   _disk_raw_rw 参照)。op: 0=read 1=write。戻り 0=OK / 非0=エラー。
 *   ※ sect は 16bit 固定(この生ブロック経路の届く範囲は先頭 32MB)。
 *   z80-tkboard で SD カード全域に届く読み書きが要るのは FatFs 側
 *   (diskio.c の disk_read/disk_write)で、そちらは 32bit 版
 *   disk_raw_rw32 を直接使っており、ここは経由しない。 */
extern unsigned char disk_raw_rw(unsigned char drive, unsigned char *buf,
                                 unsigned sect, unsigned char op);

#if defined(ARCH_Z80PACK)
/* cpmsim: drive A is a floppy of 77 x 26 x 128B (500 sectors of 512B and a rest that is not used),
 * drive I a hard disk of 255 x 128 x 128B (8160 sectors). */
#define FD_NSECT  (kind == KIND_FDA ? 500 : 8160)
#else
/* z80-tkboard: disk_raw_rw の sect が 16bit なので届く上限がそのまま上限
 * (65536 セクタ = 32MB)。SD カード自体はもっと大きいが、この生ブロック
 * 経路(/dev/fda 相当)は当面この範囲で十分。 */
#define FD_NSECT  65535
#endif

#define KIND_NONE 0
#define KIND_NULL 1
#define KIND_FDA  2
#define KIND_FDB  3

#define DEV_NFD   8                    /* DRIVER の MAX_FD(6)より広めに取る */

/* デバイス fd の現在位置(512B セクタ番号)。**DRIVER ではなくカーネルが持つ**
 * ── driver は 4096B の枠が厳しく、32bit 演算を 1 つ足すだけで溢れるため
 * (dev.h の注記)。fd 番号は DRIVER の fd_table の添字。 */
static unsigned dev_pos[DEV_NFD];

unsigned char kdev_kind(unsigned char vtype)
{
    if (vtype == VT_DEV_NULL) return KIND_NULL;
    if (vtype == VT_DEV_FDA)  return KIND_FDA;
    if (vtype == VT_DEV_FDB)  return KIND_FDB;
    return KIND_NONE;
}

/* 512B セクタ 1 本の転送。512=OK / 0=範囲外(EOF)/ -1=エラー */
static int dev_sector(unsigned char kind, unsigned char op, void *buf, unsigned sect)
{
    unsigned char drive;

    if (kind == KIND_NULL)
        return op ? 512 : 0;           /* write=捨てて成功 / read=即 EOF */

    if (kind == KIND_FDA)      drive = 0;
    else if (kind == KIND_FDB) drive = 1;
    else                       return -1;

    if (sect >= FD_NSECT) return 0;    /* 範囲外 = EOF */

    if (disk_raw_rw(drive, (unsigned char *)buf, sect, op) != 0)
        return -1;
    return 512;
}

int kdev_open(const char *abspath, unsigned char fd)
{
    int v;
    unsigned char k;

    if (fd < DEV_NFD) dev_pos[fd] = 0;

    v = vfs_resolve(abspath);
    if (v == VFS_FAT) return 0;              /* 通常の FAT ファイル */
    if (v < 0)        return -1;             /* VFS_ENOENT */

    k = kdev_kind(vfs_node_type(v));
    if (k == KIND_NONE) return -1;           /* /dev 自身や VT_FD 等は開けない */
    return (int)k;
}

int kdev_stream(unsigned char kind, unsigned char op, void *buf,
                unsigned count, unsigned char fd)
{
    unsigned done = 0;
    int rc;

    if (fd >= DEV_NFD) return -1;
    if (count == 0) return 0;
    if (count & 511u) return -1;             /* セクタ粒度のみ */

    while (done < count) {
        FS_ENTER();                          /* the disk driver is shared with FatFs */
        rc = dev_sector(kind, op, (unsigned char *)buf + done, dev_pos[fd]);
        FS_LEAVE();
        if (rc < 0) return -1;
        if (rc == 0) break;                  /* 範囲外 = EOF */
        dev_pos[fd]++;
        done += 512;
    }
    return (int)done;
}

int kdev_seek(unsigned char kind, long off, unsigned char fd)
{
    unsigned long u;

    if (kind == KIND_NULL) return -1;        /* /dev/null に位置は無い */
    if (fd >= DEV_NFD) return -1;
    if (off < 0) return -1;
    u = (unsigned long)off;
    if ((unsigned)(u & 511UL)) return -1;    /* セクタ境界のみ */
    dev_pos[fd] = (unsigned)(u >> 9);
    return 0;
}

long kdev_tell(unsigned char fd)
{
    unsigned long u;

    if (fd >= DEV_NFD) return -1L;
    u = (unsigned long)dev_pos[fd];
    return (long)(u << 9);
}

#endif /* !ARCH_X86_IA16 */
