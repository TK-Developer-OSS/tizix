#!/bin/sh
# mkfatdisk.sh - the PC-6001mkII's FAT12 volume, read only from the tape (tools/mktape.py, diskio.c): one FAT of one
# sector (diskio.c keeps it in RAM), 512B clusters, a 16-entry root.  The FAT part is made by
# ../../common-z80/mkfatdisk.sh; then only the commands in KEEP stay on it: the tape gives 100 bytes a second, and
# every command costs about one pass of the tape.
set -e
ARCH_DIR="$(cd "$(dirname "$0")" && pwd)"
TZ_ARCH=z80-pc6001
TZ_DSK=arch/z80-pc6001/mk2/disks/fat.img
TZ_NSECT=340
TZ_MKFS_OPTS="-s 1 -R 1 -r 16 -f 1 -M 0xF8 -h 0"
TZ_PAD_BYTES=
TZ_MTOOLS_OPTS=
TZ_DSK_HINT="the volume of the tape (tools/mktape.py): FAT at sector 1, one sector, 512B clusters"
KEEP="sh driver ls cat echo wc grep head tail uptime uname free df date rsyslog"
mkdir -p "$ARCH_DIR/disks"
export TZ_ARCH TZ_DSK TZ_NSECT TZ_MKFS_OPTS TZ_PAD_BYTES TZ_MTOOLS_OPTS TZ_DSK_HINT
sh "$ARCH_DIR/../../common-z80/mkfatdisk.sh"
IMG="$ARCH_DIR/disks/fat.img"
export MTOOLS_SKIP_CHECK=1
for f in $(mdir -i "$IMG" -b ::/bin); do
    n=$(basename "$f")
    case " $KEEP " in *" ${n%.*} "*) [ "${n#*.}" = bin ] && continue ;; esac
    mdel -i "$IMG" "::/bin/$n"
done
echo "kept on the tape volume: $KEEP"
