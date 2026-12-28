#===================================================================
# tizix - arch/z80-sharpmz/mz700 (Sharp MZ-700: Z80 3.5MHz, 64KB RAM, 40x25 text in display code, cassette tape)
#   make ARCH=z80-sharpmz        builds disks/tizix.wav: the tape, the kernel (disks/tizix.mzf) and then the read-only
#                                volume (disks/fat.img) in fast blocks (tools/mktape.py, diskio.c)
#   Boot: the monitor (1Z-013A, or our tools/monitor.s on MAME) loads tizix.mzf to 0x1200 and runs it.  boot.s maps
#   0x0000-0x0FFF to RAM, moves a small copier to 0xCF00, and that copies the kernel image down to 0x0100.
#   Memory: RAM everywhere (OUT E0 / OUT E1).  VRAM and the memory-mapped I/O (8255 / 8253 at 0xE000) are switched in
#   (OUT E3) only inside short routines, with interrupts off.  Kernel at 0x0100, blocks from 0x8000, block 7 (0xF000-)
#   holds the tape flags, the screen shadow and the sector cache.  MAME: python3 python/test_z80_sharpmz.py, tools/run.sh.
#===================================================================
ARCH    = z80-sharpmz
ROOTDIR = $(abspath ../../..)
SRCDIR  = $(ROOTDIR)/src
USERDIR = $(ROOTDIR)/user
OBJDIR  = $(ROOTDIR)/build/arch/z80-sharpmz/obj

# the timer is the 8253 (channel 1 = 15.7kHz / 262 -> about 60Hz, channel 2 one-shot reloaded by the ISR)
PLAT_DEF    = -DARCH_Z80_SHARPMZ -DTZ_TRIM8000 -DTICK_HZ=60 -DFF_FS_READONLY=1
PLAT_DEF_AS =
KOBJ_ARCH   = console.rel fsro.rel

CODE_LOC = 0x0120
DATA_LOC = 0x8000
NSEC     = 200          # kernel image = 200 * 128B from 0x0100 (boot.s KLEN): less tape to read

MZF    = disks/tizix.mzf
DISK   = disks/tizix.wav
FATDSK = disks/fat.img

# Packages on the disk (arch/packages.mk); left out: the newer CORE and NET commands
PACKAGES    ?= MINIMAL CORE NET
PKG_EXCLUDE ?= $(PKG_CORE_MORE) $(PKG_NET_MORE)

include ../../common-sdcc.mk

$(OBJDIR)/boot.rel: boot.s | $(OBJDIR)
	$(AS) $(ASFLAGS) -o $@ boot.s
$(OBJDIR)/boot.ihx: $(OBJDIR)/boot.rel
	sdldz80 -n -i $@ $<

$(OBJDIR)/kernel.bin: $(OBJDIR)/kernel.ihx
	makebin -s 32768 $< $(OBJDIR)/kernel.img
	@python3 kernel_end.py $(OBJDIR)/kernel.map $(NSEC)
	dd if=$(OBJDIR)/kernel.img of=$@ bs=128 skip=2 count=$(NSEC) 2>/dev/null

$(MZF): $(OBJDIR)/boot.ihx $(OBJDIR)/kernel.bin mkmzf.py
	@mkdir -p $(dir $@)
	python3 mkmzf.py $(OBJDIR)/boot.ihx $(OBJDIR)/kernel.bin $@

# the tape: the MZF (the kernel, for the monitor) and then the volume in fast blocks (diskio.c)
$(DISK): $(MZF) $(FATDSK) tools/mktape.py
	python3 tools/mktape.py $(MZF) $(FATDSK) $@
