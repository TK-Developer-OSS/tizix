#===================================================================
# tizix - arch/z80-x1/x1turbo (Sharp X1turbo: Z80 4MHz, 64KB RAM, Z80 CTC, text VRAM in I/O space, 2D floppy)
#   make ARCH=z80-x1       builds disks/tizix.2d (a raw 2D image: 40 cyl x 2 sides x 16 x 256B, 320KB)
#   Boot: the IPL ROM reads the IPL record (disk sector 0), loads SIZE bytes from its start sector to the load
#   address (0x0100) and runs it.  Disk sector 1 is unused; sector 2 on is one FAT12 volume whose reserved sectors
#   hold the kernel image (FatFs sector 2 = disk sector 6), as arch/z80-trs80.
#   Timer: CTC channel 0 (4MHz / 256 / 156 = about 100Hz), IM 2 with the table at 0x00F0.
#   The plain X1 has no CTC, so it is not a target (no timer interrupt for preemption).
#   Runs on MAME (x1turbo) with our own stand-in ROMs (tools/mkroms.py); see README.md for what is still provisional.
#===================================================================
ARCH    = z80-x1
ROOTDIR = $(abspath ../../..)
SRCDIR  = $(ROOTDIR)/src
USERDIR = $(ROOTDIR)/user
OBJDIR  = $(ROOTDIR)/build/arch/z80-x1/obj

PLAT_DEF    = -DARCH_Z80_X1 -DTZ_TRIM8000 -DTICK_HZ=100
PLAT_DEF_AS =
KOBJ_ARCH   = console.rel

CODE_LOC = 0x0120
DATA_LOC = 0x8000
NSEC     = 254          # kernel image = 254 * 128B = 127 sectors of 256B, from 0x0100 (the IPL record's size)

DISK   = disks/tizix.2d
FATDSK = disks/fat.img

# Packages on the disk (arch/packages.mk); left out: the newer CORE and NET commands
PACKAGES    ?= MINIMAL CORE NET
PKG_EXCLUDE ?= $(PKG_CORE_MORE) $(PKG_NET_MORE)

include ../../common-sdcc.mk

$(OBJDIR)/kernel.bin: $(OBJDIR)/kernel.ihx
	makebin -s 32768 $< $(OBJDIR)/kernel.img
	@python3 kernel_end.py $(OBJDIR)/kernel.map $(NSEC)
	dd if=$(OBJDIR)/kernel.img of=$@ bs=128 skip=2 count=$(NSEC) 2>/dev/null

$(DISK): $(OBJDIR)/kernel.bin $(FATDSK) mkdisk.py
	python3 mkdisk.py $(OBJDIR)/kernel.bin $(FATDSK) $@

# run on MAME in a window (tools/run.sh)
# (no dependency on $(DISK): that would rebuild every tzcc command each time; `make all` first, or it is built when missing)
run:
	@test -f $(DISK) || $(MAKE) all
	sh tools/run.sh $(DISK)
.PHONY: run
