#!/bin/sh
# mkfatdisk.sh - the Enterprise disk's FAT12 volume (1439 sectors of 512B: the 1440 of a 720KB disk less sector 0).
# Its reserved sectors hold the kernel image and hi.s (mkdisk.py puts them there); sector 0
# is made by mkdisk.py too.  The FAT part is made by ../../common-z80/mkfatdisk.sh.
set -e
ARCH_DIR="$(cd "$(dirname "$0")" && pwd)"
TZ_ARCH=z80-enterprise
TZ_DSK=arch/z80-enterprise/ep128/disks/fat.img
TZ_NSECT=1439
TZ_MKFS_OPTS="-s 2 -R 80 -r 112 -f 2 -M 0xF9 -g 2/9 -h 0"
TZ_PAD_BYTES=
TZ_MTOOLS_OPTS=
TZ_DSK_HINT=
mkdir -p "$ARCH_DIR/disks"
export TZ_ARCH TZ_DSK TZ_NSECT TZ_MKFS_OPTS TZ_PAD_BYTES TZ_MTOOLS_OPTS TZ_DSK_HINT
exec sh "$ARCH_DIR/../../common-z80/mkfatdisk.sh"
