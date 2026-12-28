#===================================================================
# tizix - arch/z80-pc6001/mk2 (NEC PC-6001mkII / PC-6601: Z80 4MHz, 64KB RAM, cassette tape)
#   make ARCH=z80-pc6001        builds disks/tizix.p6: the tape as the bytes the sub CPU hands over (MAME's cart2):
#                               the kernel in blocks, then the read-only volume (disks/fat.img) (tools/mktape.py)
#   Boot: our stand-in ROM (tools/p6rom.s) loads the kernel blocks to 0x0100 and starts it.  On a real machine a
#   loader would have to do that (not written).
#   Memory: all RAM (ports 0xF0 / 0xF1).  The text VRAM is RAM at 0xE000 (N60 32x16), so the process blocks stop
#   at 0xDFFF.  The IM 2 table is at 0xF000 (I = 0xF0): keys 0x02 / 0x14, timer 0x06, tape 0x08 / 0x12.
#   MAME: python3 python/test_z80_pc6001.py, tools/run.sh.
#===================================================================
ARCH    = z80-pc6001
ROOTDIR = $(abspath ../../..)
SRCDIR  = $(ROOTDIR)/src
USERDIR = $(ROOTDIR)/user
OBJDIR  = $(ROOTDIR)/build/arch/z80-pc6001/obj

# the timer (vector 0x06): 1950Hz / (port 0xF6 + 1) = 97.5Hz
PLAT_DEF    = -DARCH_Z80_PC6001 -DTZ_TRIM8000 -DTICK_HZ=100 -DFF_FS_READONLY=1
PLAT_DEF_AS =
KOBJ_ARCH   = console.rel fsro.rel

CODE_LOC = 0x0120
DATA_LOC = 0x8000
NSEC     = 200          # kernel image = 200 * 128B from 0x0100 (50 tape blocks)

DISK   = disks/tizix.p6
FATDSK = disks/fat.img

# Packages on the disk (arch/packages.mk); left out: the newer CORE and NET commands
PACKAGES    ?= MINIMAL CORE NET
PKG_EXCLUDE ?= $(PKG_CORE_MORE) $(PKG_NET_MORE)

include ../../common-sdcc.mk

$(OBJDIR)/kernel.bin: $(OBJDIR)/kernel.ihx
	makebin -s 32768 $< $(OBJDIR)/kernel.img
	@python3 kernel_end.py $(OBJDIR)/kernel.map $(NSEC)
	dd if=$(OBJDIR)/kernel.img of=$@ bs=128 skip=2 count=$(NSEC) 2>/dev/null

# the tape: the kernel blocks, then the volume's sectors in use, then an end block (diskio.c, tools/p6rom.s)
$(DISK): $(OBJDIR)/kernel.bin $(FATDSK) tools/mktape.py
	python3 tools/mktape.py $(OBJDIR)/kernel.bin $(FATDSK) $@
