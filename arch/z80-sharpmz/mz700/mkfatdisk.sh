#!/bin/sh
# mkfatdisk.sh - the MZ-700's FAT12 volume, read only from the tape (tools/mktape.py, diskio.c): 170KB, one FAT of
# one sector (diskio.c keeps it in RAM), 512B clusters, a 16-entry root.  The kernel is the MZF at the head of the tape.
# The FAT part is made by ../../common-z80/mkfatdisk.sh.
set -e
ARCH_DIR="$(cd "$(dirname "$0")" && pwd)"
TZ_ARCH=z80-sharpmz
TZ_DSK=arch/z80-sharpmz/mz700/disks/fat.img
TZ_NSECT=340
TZ_MKFS_OPTS="-s 1 -R 1 -r 16 -f 1 -M 0xF8 -h 0"
TZ_PAD_BYTES=
TZ_MTOOLS_OPTS=
TZ_DSK_HINT="the volume of the tape (tools/mktape.py): FAT at sector 1, one sector, 512B clusters"
mkdir -p "$ARCH_DIR/disks"
export TZ_ARCH TZ_DSK TZ_NSECT TZ_MKFS_OPTS TZ_PAD_BYTES TZ_MTOOLS_OPTS TZ_DSK_HINT
exec sh "$ARCH_DIR/../../common-z80/mkfatdisk.sh"
