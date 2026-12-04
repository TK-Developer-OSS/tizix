#===================================================================
# tizix - arch/z80-gb/mbc3a (Game Boy, MBC3 cartridge with RTC, task #390)
#   Cartridge: MouseBiteLabs MBC3 Type A board (M29F160 2MB flash, 32KB SRAM, RTC) with a donor MBC3A.
#   ROM: bank 0 = crt0, the helpers FatFs calls, the constants of the kernel (sdcc --constseg KCONST);
#        bank 1 = the C of the kernel (the common src/ and the DRIVER, user/driver.c; sdcc --codeseg CODE1);
#        banks 2 / 3 = FatFs with writing, split in two by tools/ffbank.py (ffbank.s calls into them);
#        bank 4.. = a FAT12 image (the first 64KB sector of the flash after the kernel), then the commands.
#   SRAM: 4 banks of 8KB at 0xA000 = blocks 1..4, one process each. Commands are built with SDCC for the
#   SM83, linked at 0xA000 (user/crt0cmd.s). Runs on MAME's gameboy driver (tools/run.py), with a boot ROM of our
#   own (tools/bootrom.s) in place of Nintendo's dmg_boot.bin.
#   The header logo is left out by default (makebin -yN): emulators do not check it and whether to put
#   Nintendo's logo bytes into the image is still TK's call. LOGO=1 lets makebin copy it.
#===================================================================
# TZARCH, not ARCH: the top Makefile passes ARCH=z80-gb on the command line
TZARCH  = z80-gb/mbc3a
ROOTDIR = $(abspath ../../..)
SRCDIR  = $(ROOTDIR)/src
USERDIR = $(ROOTDIR)/user
OBJDIR  = $(ROOTDIR)/build/arch/z80-gb/mbc3a/obj
UOBJ    = $(ROOTDIR)/build/arch/z80-gb/mbc3a/user

CC      = sdcc
AS      = sdasgb
LD      = sdldgb
DEFS    = -DARCH_Z80_GB -DCON_RX_KERNEL -DTICK_HZ=100 -DGB_DISK_NLOG=$(DISK_NLOG)
CFLAGS  = -msm83 -c --sdcccall 0 --opt-code-size --constseg KCONST $(CODESEG) -I$(SRCDIR) -I. $(DEFS)
CODESEG = --codeseg CODE1
UCFLAGS = -msm83 -c --sdcccall 0 --opt-code-size -I$(USERDIR) -I$(SRCDIR) $(DEFS)

ROM     = tizix.gb
FATDSK  = $(OBJDIR)/fatdisk.img
# the disk (diskio.c): DISK_NLOG parts of 64KB with 127 sectors each (508KB), the log and a spare, in the flash from bank 4
DISK_NLOG  = 8
DISK_SECT  = $(shell expr $(DISK_NLOG) \* 127)
DISK_BANKS = $(shell expr \( $(DISK_NLOG) + 2 \) \* 4)
FLASHDSK   = $(OBJDIR)/flashdisk.img

# crt0 first. BANK0: in ROM bank 0 (area _CODE), everything FatFs calls from its banks among them;
# the rest of the C is in bank 1 (_CODE1); ffa / ffb = FatFs in banks 2 / 3 (generated, tools/ffbank.py)
BANK0 = crt0.rel flash.rel ffbank.rel ffstub.rel diskio.rel gblib.rel rtc.rel ivthelpers.rel
KOBJ  = $(BANK0) console.rel init.rel kernel.rel builtin.rel kexec.rel fatcmd.rel vfs.rel pipe.rel dev.rel io.rel \
        driver.rel ffa.rel ffb.rel
FFA_BANK = 2
FFB_BANK = 3
KRELS = $(addprefix $(OBJDIR)/,$(KOBJ))

# sh and the scratch commands use user/stdio.h (drv_tbl macros); the coreutils are written against tzcc's
# tizix.h and are built from a copy next to user/inc/ (stdio.h = tizix.h), with the runtime of libgbu.lib.
CMDS   = sh hello a b blk wak t2 test1 cp_dbg date_dbg
GBCMDS = hwclock
TZCMDS = flashtst vi cat cp date dd df du echo free grep head history id ls mkdir mv rm rmdir rsyslog sed \
         sleep spawn spawnc tail tee touch uname uniq uptime wc whoami
UBINS  = $(addprefix $(UOBJ)/,$(addsuffix .bin,$(CMDS) $(TZCMDS) $(GBCMDS)))
ULIB   = $(UOBJ)/crt0cmd.rel $(UOBJ)/gbsyms.rel $(UOBJ)/string.rel
TZLIB  = $(UOBJ)/libgbu.lib
TZCFLAGS = -msm83 -c --sdcccall 0 --opt-code-size -Iuser/inc -I$(USERDIR) $(DEFS)

MAKEBIN_FLAGS = -Z -yo 4 -yt 0x10 -ya 4 -yn TIZIX -yc -yk TZ
ifneq ($(LOGO),1)
MAKEBIN_FLAGS += -yN
endif

.PHONY: all clean run size user
.DELETE_ON_ERROR:
.SECONDARY:

# MAME's gameboy driver wants dmg_boot.bin: ours (tools/bootrom.s), on the rompath build/.../mame
BOOTROM = $(ROOTDIR)/build/arch/z80-gb/mbc3a/mame/gameboy/dmg_boot.bin

all: $(ROM) $(BOOTROM)
$(BOOTROM): tools/bootrom.s | $(OBJDIR)
	mkdir -p $(dir $@)
	$(AS) -o $(OBJDIR)/bootrom.rel $<
	$(LD) -n -i $(OBJDIR)/bootrom.ihx $(OBJDIR)/bootrom.rel
	python3 tools/ihx2bin.py $(OBJDIR)/bootrom.ihx 0 $@

$(OBJDIR) $(UOBJ):
	mkdir -p $@

$(OBJDIR)/%.rel: $(SRCDIR)/%.c $(wildcard $(SRCDIR)/*.h) | $(OBJDIR)
	$(CC) $(CFLAGS) -o $@ $<

$(OBJDIR)/driver.rel: $(USERDIR)/driver.c $(wildcard $(SRCDIR)/*.h) | $(OBJDIR)
	$(CC) $(CFLAGS) -o $@ $<

$(OBJDIR)/%.rel: %.c include/hw.h font.h | $(OBJDIR)
	$(CC) $(CFLAGS) -o $@ $<

$(OBJDIR)/%.rel: %.s | $(OBJDIR)
	$(AS) -plosgff -o $@ $<

$(addprefix $(OBJDIR)/,$(BANK0)): CODESEG =

# FatFs: SDCC's assembly of ff.c, split into the two banks and the entries in bank 0
$(OBJDIR)/ff.asm: $(SRCDIR)/ff.c $(wildcard $(SRCDIR)/*.h) | $(OBJDIR)
	$(CC) $(CFLAGS) -S -o $@ $<
$(OBJDIR)/ff.asm: CODESEG =
$(OBJDIR)/ffa.s $(OBJDIR)/ffb.s $(OBJDIR)/ffstub.s &: $(OBJDIR)/ff.asm tools/ffbank.py
	python3 tools/ffbank.py $< $(OBJDIR)/ffa.s $(OBJDIR)/ffb.s $(OBJDIR)/ffstub.s
$(OBJDIR)/ffa.rel $(OBJDIR)/ffb.rel $(OBJDIR)/ffstub.rel: %.rel: %.s
	$(AS) -plosgff -o $@ $<

# each bank must fit, and the C statics end below 0xCB00 (the stacks of blocks 1..4, src/kexec.c): tools/checkmap.py
$(OBJDIR)/kernel.ihx: $(KRELS)
	$(CC) -msm83 --sdcccall 0 --no-std-crt0 --code-loc 0x0200 --data-loc 0xC000 -Wl-m \
		-Wl-b_CODE1=0x4000 -Wl-b_FFA=0x$(FFA_BANK)4000 -Wl-b_FFB=0x$(FFB_BANK)4000 -o $@ $(KRELS)
	@python3 tools/checkmap.py $(OBJDIR)/kernel.map

# ---- commands (SM83, linked at 0xA000) ----
$(UOBJ)/%.rel: user/%.s | $(UOBJ)
	$(AS) -plosgff -o $@ $<

$(UOBJ)/%.rel: $(USERDIR)/%.c | $(UOBJ)
	$(CC) $(UCFLAGS) -o $@ $<

$(UOBJ)/tz/%.c: $(USERDIR)/%.c | $(UOBJ)
	mkdir -p $(UOBJ)/tz
	cp $< $@

$(UOBJ)/tz/%.rel: $(UOBJ)/tz/%.c $(wildcard user/inc/*.h)
	$(CC) $(TZCFLAGS) -o $@ $<

# a command of this cartridge only (user/ here, written like the coreutils)
$(UOBJ)/gb/%.rel: user/%.c $(wildcard user/inc/*.h)
	mkdir -p $(UOBJ)/gb
	$(CC) $(TZCFLAGS) -o $@ $<

$(addprefix $(UOBJ)/,$(addsuffix .ihx,$(GBCMDS))): $(UOBJ)/%.ihx: $(UOBJ)/gb/%.rel $(ULIB) $(TZLIB)
	$(LD) -n -i $@ -b _CODE=0xA000 -m -w $(ULIB) $< -l $(TZLIB)

$(UOBJ)/gbrt.rel: user/gbrt.c $(wildcard user/inc/*.h) | $(UOBJ)
	$(CC) $(TZCFLAGS) -o $@ $<

$(TZLIB): $(UOBJ)/gbtramp.rel $(UOBJ)/gbrt.rel $(UOBJ)/string.rel $(UOBJ)/stdlib.rel $(UOBJ)/tz/getopt.rel
	rm -f $@
	sdar -rc $@ $^

$(UOBJ)/%.ihx: $(UOBJ)/%.rel $(ULIB) $(TZLIB)
	$(LD) -n -i $@ -b _CODE=0xA000 -m -w $(ULIB) $< -l $(TZLIB)

# ---- the coreutils: built by tzcc --tizix-user-sm83 (position independent, BC = the base address) ----
#   doc/tzcc-sm83.md. Linked at 0 (every label is an offset); kexec gives BC = where the image was loaded.
PICDIR   = $(UOBJ)/pic
TZCC     = $(ROOTDIR)/tzcc/tzcc
PICFIX   = $(ROOTDIR)/tzcc/jrfix_sm83.py
PICDEFS  = -DARCH_Z80_GB -DCON_RX_KERNEL -DTICK_HZ=100 --sm83-xip
PICSTART = $(PICDIR)/gbsyms_tz.rel $(PICDIR)/crt0_xip.rel
PICLIB   = $(PICDIR)/libtzcgb.lib

$(TZCC): $(wildcard $(ROOTDIR)/tzcc/*.c $(ROOTDIR)/tzcc/*.h)
	$(MAKE) -C $(ROOTDIR)/tzcc tzcc

$(PICDIR)/.hdrs: $(wildcard $(USERDIR)/*.h $(ROOTDIR)/tzcc/include/*.h)
	mkdir -p $(PICDIR)
	for h in $(USERDIR)/*.h; do cp "$$h" $(PICDIR)/; done
	cp $(ROOTDIR)/tzcc/include/tizix.h $(PICDIR)/stdio.h
	cp $(ROOTDIR)/tzcc/include/string.h $(ROOTDIR)/tzcc/include/stdlib.h $(ROOTDIR)/tzcc/include/ctype.h $(PICDIR)/
	touch $@

$(PICDIR)/gbsyms_tz.rel $(PICDIR)/crt0_xip.rel $(PICDIR)/tzctramp.rel $(PICDIR)/tzxb.rel: $(PICDIR)/%.rel: tzc/%.s | $(PICDIR)/.hdrs
	$(AS) -plosgff -o $@ $<

$(PICDIR)/%.c: $(USERDIR)/%.c | $(PICDIR)/.hdrs
	cp $< $@

$(PICDIR)/rt.stamp: tzc/tzcrt.c tzc/split.py | $(PICDIR)/.hdrs
	python3 tzc/split.py $(PICDIR)/rt > /dev/null
	cp $(PICDIR)/*.h $(PICDIR)/rt/
	touch $@

# vi on the 20 x 18 screen with the soft keyboard (12 rows shown): 11 text rows and the status row, 19 columns, no file name
$(PICDIR)/vi.s: PICDEFS += -DTROWS=11 -DTCOLS=19 -DVI_NO_NAME

$(PICDIR)/%.s: $(PICDIR)/%.c $(TZCC)
	$(TZCC) --tizix-user-sm83 $(PICDEFS) -o $@ $<

$(PICDIR)/%.rel: $(PICDIR)/%.s $(PICFIX)
	python3 $(PICFIX) $< $@ --as $(AS) --xip

$(PICLIB): $(PICDIR)/tzctramp.rel $(PICDIR)/tzxb.rel $(PICDIR)/rt.stamp $(TZCC) $(PICFIX)
	rm -f $@
	for f in $(PICDIR)/rt/*.c; do b=$${f%.c}; \
	  $(TZCC) --tizix-user-sm83 $(PICDEFS) -o $$b.s $$f && python3 $(PICFIX) $$b.s $$b.rel --as $(AS) --xip || exit 1; done
	sdar -rc $@ $(PICDIR)/tzctramp.rel $(PICDIR)/tzxb.rel $(PICDIR)/rt/*.rel

$(addprefix $(UOBJ)/,$(addsuffix .ihx,$(TZCMDS))): $(UOBJ)/%.ihx: $(PICDIR)/%.rel $(PICSTART) $(PICLIB)
	$(LD) -n -i $@ -b _CODE=0x4000 -b _DATA=0x1000 -m $(PICSTART) $< -l $(PICLIB)

$(addprefix $(UOBJ)/,$(addsuffix .bin,$(TZCMDS))): $(UOBJ)/%.bin: $(UOBJ)/%.ihx
	python3 tools/ihx2xip.py $< $@ $(UOBJ)/$*.xcode

# the ROM banks of the commands: after the disk image, in the order of TZCMDS (the bank is in the file's header)
XROM = $(OBJDIR)/xrom.img
$(XROM): $(addprefix $(UOBJ)/,$(addsuffix .bin,$(TZCMDS))) tools/mkxrom.py Makefile
	python3 tools/mkxrom.py $(shell expr 4 + $(DISK_BANKS)) $@ $(UOBJ) $(TZCMDS)

$(UOBJ)/%.bin: $(UOBJ)/%.ihx
	python3 tools/ihx2bin.py $< 0xA000 $@

user: $(UBINS)

$(FATDSK): $(UBINS) $(XROM) etc/rc Makefile
	rm -f $(FATDSK)
	cd $(ROOTDIR) && TZ_ARCH=$(TZARCH) TZ_DSK=build/arch/z80-gb/mbc3a/obj/fatdisk.img TZ_NSECT=$(DISK_SECT) \
		TZ_MKFS_OPTS= TZ_PAD_BYTES= TZ_MTOOLS_OPTS= TZ_DSK_HINT= sh arch/common-z80/mkfatdisk.sh >/dev/null

$(FLASHDSK): $(FATDSK) tools/mkflashdisk.py
	python3 tools/mkflashdisk.py $< $(DISK_NLOG) $@

$(ROM): $(OBJDIR)/kernel.ihx $(FLASHDSK) $(XROM)
	makebin $(MAKEBIN_FLAGS) $< $(OBJDIR)/kernel.gb
	cat $(OBJDIR)/kernel.gb $(FLASHDSK) $(XROM) > $@
	python3 tools/fixheader.py $@

size: $(OBJDIR)/kernel.ihx
	@python3 tools/checkmap.py $(OBJDIR)/kernel.map

run: $(ROM) $(BOOTROM)
	python3 tools/run.py $(ROM)

clean:
	rm -rf $(OBJDIR) $(UOBJ) $(ROM) $(dir $(BOOTROM))
