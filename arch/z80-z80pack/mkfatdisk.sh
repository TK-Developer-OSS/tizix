#!/bin/sh
# mkfatdisk.sh - the FAT12 disk of z80pack (drive I of cpmsim = disks/drivei.dsk)
#
#   作り方は z80-tkboard と共通で ../common-z80/mkfatdisk.sh にある。ここにあるのは
#   cpmsim のハードディスクに依る寸法だけ:
#     255 tracks x 128 sectors x 128B = 4177920B = 8160 sectors of 512B.
#   丸ごと作り直したいときは make cleandisk。
TZ_ARCH=z80-z80pack
TZ_DSK=arch/z80-z80pack/disks/drivei.dsk
TZ_NSECT=8160
# -s 2: clusters of 1KB, the smallest that FAT12 allows for 4MB (at most 4084 clusters)
TZ_MKFS_OPTS="-s 2"
TZ_PAD_BYTES=
TZ_MTOOLS_OPTS=exclusive
TZ_DSK_HINT=
export TZ_ARCH TZ_DSK TZ_NSECT TZ_MKFS_OPTS TZ_PAD_BYTES TZ_MTOOLS_OPTS TZ_DSK_HINT
exec sh "$(dirname "$0")/../common-z80/mkfatdisk.sh"
