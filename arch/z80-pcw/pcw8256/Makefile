#===================================================================
# tizix - arch/z80-pcw/pcw8256 (Amstrad PCW8256: Z80 3.4MHz, 256KB RAM, uPD765 floppy, 720 x 256 bitmap screen)
#   make ARCH=z80-pcw     builds disks/pcw.dsk (a "MV - CPC" DSK: 40 tracks, one side, 9 x 512B sectors, ids 0x41-0x49,
#                         the same layout as arch/z80-amstradcpc)
#   Boot: the PCW has no boot ROM; at power on the printer controller hands the Z80 a short program.  Ours
#   (tools/stage1.s, inside our stand-in printer controller ROM made by tools/mkroms.py) reads physical sector 0 to
#   0x9000 and jumps there.  boot.s (that sector) loads the font and key tables into bank 5, hi.s to 0xF000 (bank 7)
#   and the kernel (64 sectors) to 0x0100, and jumps to 0x0100.  The disk is the boot sector followed by one FAT12
#   volume (359 sectors) whose reserved sectors hold the kernel, hi.s and its data.
#   RAM is 0x0000-0xEFFF for the kernel and processes (banks 0, 1, 2, 7); 0xF000 and up is hi.s.  The screen is in banks
#   4 and 5, the roller RAM (the line address table) in bank 6.  See README.md.
#===================================================================
ARCH    = z80-pcw
ROOTDIR = $(abspath ../../..)
SRCDIR  = $(ROOTDIR)/src
USERDIR = $(ROOTDIR)/user
OBJDIR  = $(ROOTDIR)/build/arch/z80-pcw/obj

# the interrupt is 300Hz, crt0.s passes on one in six
PLAT_DEF    = -DARCH_Z80_PCW -DTZ_TRIM8000 -DTICK_HZ=50
PLAT_DEF_AS =
KOBJ_ARCH   = console.rel

CODE_LOC = 0x0120
DATA_LOC = 0x8000
NSEC     = 254          # kernel image = 254 * 128B = 63.5 sectors of 512B, from 0x0100 (boot.s KSECT = 64)

DISK   = disks/pcw.dsk
FATDSK = disks/fat.img

# Packages on the disk (arch/packages.mk); left out: the newer CORE and NET commands
PACKAGES    ?= MINIMAL CORE NET
PKG_EXCLUDE ?= $(PKG_CORE_MORE) $(PKG_NET_MORE)

include ../../common-sdcc.mk

$(OBJDIR)/boot.rel: boot.s | $(OBJDIR)
	$(AS) $(ASFLAGS) -o $@ boot.s
$(OBJDIR)/boot.ihx: $(OBJDIR)/boot.rel
	sdldz80 -n -i $@ $<
$(OBJDIR)/hi.rel: hi.s font.inc keys.inc | $(OBJDIR)
	$(AS) $(ASFLAGS) -o $@ hi.s
$(OBJDIR)/hi.ihx: $(OBJDIR)/hi.rel
	sdldz80 -n -i $@ $<

$(OBJDIR)/kernel.bin: $(OBJDIR)/kernel.ihx
	makebin -s 32768 $< $(OBJDIR)/kernel.img
	@python3 tools/kernel_end.py $(OBJDIR)/kernel.map $(NSEC)
	dd if=$(OBJDIR)/kernel.img of=$@ bs=128 skip=2 count=$(NSEC) 2>/dev/null

# disks/fat.img = the FAT12 volume (made by mkfatdisk.sh, kept between builds; never modified here);
# disks/pcw.dsk = boot sector + volume + the kernel and hi.s in its reserved sectors, as a DSK (rebuilt when they change)
$(DISK): $(OBJDIR)/boot.ihx $(OBJDIR)/hi.ihx $(OBJDIR)/kernel.bin $(FATDSK) mkdisk.py
	python3 mkdisk.py $(OBJDIR)/boot.ihx $(OBJDIR)/hi.ihx $(OBJDIR)/kernel.bin $(FATDSK) $@

# run on MAME in a window (tools/run.sh, at the lowest priority)
# (no dependency on $(DISK): that would rebuild every tzcc command each time; `make all` first, or it is built when missing)
run:
	@test -f $(DISK) || $(MAKE) all
	sh tools/run.sh $(DISK)
.PHONY: run
