#!/bin/sh
# mkfatdisk.sh - the X1turbo disk's FAT12 volume (the 2D disk less its first two 256B sectors = 639 x 512B).  Its
# reserved sectors hold the kernel image (mkdisk.py puts it there).  The FAT part is made by ../../common-z80/mkfatdisk.sh.
set -e
ARCH_DIR="$(cd "$(dirname "$0")" && pwd)"
TZ_ARCH=z80-x1
TZ_DSK=arch/z80-x1/x1turbo/disks/fat.img
TZ_NSECT=639
TZ_MKFS_OPTS="-s 2 -R 66 -r 112 -f 2 -M 0xFD -g 2/16 -h 0"
TZ_PAD_BYTES=
TZ_MTOOLS_OPTS=
TZ_DSK_HINT=
mkdir -p "$ARCH_DIR/disks"
export TZ_ARCH TZ_DSK TZ_NSECT TZ_MKFS_OPTS TZ_PAD_BYTES TZ_MTOOLS_OPTS TZ_DSK_HINT
exec sh "$ARCH_DIR/../../common-z80/mkfatdisk.sh"
