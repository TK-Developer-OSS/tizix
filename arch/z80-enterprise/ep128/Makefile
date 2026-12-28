#===================================================================
# tizix - arch/z80-enterprise/ep128 (Enterprise 128: Z80 4MHz, 128KB RAM, Dave paging, Nick video, EXDOS WD1770 floppy)
#   make ARCH=z80-enterprise     builds disks/ep128.img (a raw 720KB disk: 80 cylinders, 2 sides, 9 x 512B, ids 1-9;
#                                physical sector p = cylinder p / 18, side p / 9 % 2, id p % 9 + 1)
#   Boot: our stand-in system ROM (tools/exos.s, made into ~/mame/roms/ep128 by tools/mkroms.py) copies its loader to
#   0xE000, maps RAM, reads hi.s (8 sectors) to 0xF000 and the kernel (64 sectors) to 0x0100 with the WD1770, and jumps
#   to 0x0100.  The disk is an unused sector 0 followed by one FAT12 volume whose reserved sectors hold the kernel and
#   hi.s (the layout of arch/z80-amstradcpc).
#   RAM is 0x0000-0xEFFF for the kernel and processes (segments F8-FB); 0xF000 and up is hi.s (the screen code, font,
#   key tables and a text copy of the screen).  The screen is in video RAM segment FC, the line parameter table in FD;
#   both are mapped only inside hi.s.  See README.md.
#===================================================================
ARCH    = z80-enterprise
ROOTDIR = $(abspath ../../..)
SRCDIR  = $(ROOTDIR)/src
USERDIR = $(ROOTDIR)/user
OBJDIR  = $(ROOTDIR)/build/arch/z80-enterprise/obj

# Dave's 50Hz interrupt
PLAT_DEF    = -DARCH_Z80_ENTERPRISE -DTZ_TRIM8000 -DTICK_HZ=50
PLAT_DEF_AS =
KOBJ_ARCH   = console.rel

CODE_LOC = 0x0120
DATA_LOC = 0x8000
NSEC     = 254          # kernel image = 254 * 128B = 63.5 sectors of 512B, from 0x0100 (exos.s KSECT = 64)

DISK   = disks/ep128.img
FATDSK = disks/fat.img

# Packages on the disk (arch/packages.mk); left out: the newer CORE and NET commands
PACKAGES    ?= MINIMAL CORE NET
PKG_EXCLUDE ?= $(PKG_CORE_MORE) $(PKG_NET_MORE)

include ../../common-sdcc.mk

$(OBJDIR)/hi.rel: hi.s font.inc keys.inc | $(OBJDIR)
	$(AS) $(ASFLAGS) -o $@ hi.s
$(OBJDIR)/hi.ihx: $(OBJDIR)/hi.rel
	sdldz80 -n -i $@ $<

$(OBJDIR)/kernel.bin: $(OBJDIR)/kernel.ihx
	makebin -s 32768 $< $(OBJDIR)/kernel.img
	@python3 tools/kernel_end.py $(OBJDIR)/kernel.map $(NSEC)
	dd if=$(OBJDIR)/kernel.img of=$@ bs=128 skip=2 count=$(NSEC) 2>/dev/null

# disks/fat.img = the FAT12 volume (made by mkfatdisk.sh, kept between builds; never modified here);
# disks/ep128.img = sector 0 + volume + the kernel and hi.s in its reserved sectors (rebuilt when they change)
$(DISK): $(OBJDIR)/hi.ihx $(OBJDIR)/kernel.bin $(FATDSK) mkdisk.py
	python3 mkdisk.py $(OBJDIR)/hi.ihx $(OBJDIR)/kernel.bin $(FATDSK) $@

# run on MAME in a window (tools/run.sh, at the lowest priority)
# (no dependency on $(DISK): that would rebuild every tzcc command each time; `make all` first, or it is built when missing)
run:
	@test -f $(DISK) || $(MAKE) all
	sh tools/run.sh $(DISK)
.PHONY: run
