#===================================================================
# tizix - arch/m6502/nes (NES / Famicom cartridge, task #389)
#   Cartridge: PRG ROM 32KB (28C256) at 0x8000, CHR ROM (28C256), a 62256 as 4 banks of 8KB at 0x6000,
#   an SD card bit-banged through one latch at 0x5000 (crt0.s).
#   The kernel is built with SDCC for the 6502. SDCC gives every function static memory for its parameters,
#   locals and temporaries; tools/cstack.py overlays them by call depth (a compiled stack), so that they fit
#   the console's 2KB.
#===================================================================
TZARCH  = m6502/nes
ROOTDIR = $(abspath ../../..)
SRCDIR  = $(ROOTDIR)/src
USERDIR = $(ROOTDIR)/user
OBJDIR  = $(ROOTDIR)/build/arch/m6502/nes/obj
CSDIR   = $(OBJDIR)/cs
OVDIR   = $(OBJDIR)/ov

SDCCBIN ?= /opt/sdcc-4.5.0/bin
CC      = $(SDCCBIN)/sdcc
AS      = $(SDCCBIN)/sdas6500
DEFS    = -DARCH_M6502_NES -DCON_RX_KERNEL -DTICK_HZ=60 -DSH_PIPE_FILE
CFLAGS  = -mmos6502 --opt-code-size -I$(SRCDIR) -I. $(DEFS)

ROM     = tizix.nes
KSRC    = init kernel builtin kexec fatcmd vfs pipe io
# ff: this port's own copy of FatFs (see the note in ff.c); gate: the entries a command calls; kbd: the soft keyboard; con: the console's output; rt: the
# commands' runtime
ASRC    = ff diskio dev_nes gate kbd con rt
# from user/: the DRIVER (the kernel calls of the commands) and the C library, in the ROM here
USRC    = driver string stdlib
# make SELFTEST=1: a kernel that runs selftest.c after the mount (its own build directory and image)
ifeq ($(SELFTEST),1)
OBJDIR  = $(ROOTDIR)/build/arch/m6502/nes/obj-selftest
ROM     = $(OBJDIR)/tizix-selftest.nes
ASRC   += selftest
# the selftest runs before any command: its kernel may use the commands' zero page too
ZPLIMIT = 0xE0
# no braces here: sdcc takes {...} on its command line as one of its own substitutions
DEFS   += '-DPLAT_LATE_INIT()=nes_selftest()' -Wp-include,$(CURDIR)/selftest.h
endif
KASM    = $(addprefix $(OBJDIR)/,$(addsuffix .asm,$(KSRC) $(ASRC) $(USRC)))
KRELS   = $(OBJDIR)/crt0.rel $(addprefix $(OVDIR)/,$(addsuffix .rel,$(KSRC) $(ASRC) $(USRC) ovltab)) $(CSDIR)/cstack.rel
NOVL    = $(shell grep -c '^[a-z0-9_]*:' overlays.txt)
OVLBASE = $(shell python3 -c "print(' '.join('-Wl-bOVL%d=0x%x7000' % (i, i) for i in range(1, $(NOVL) + 1)))")

.PHONY: all clean run size selftest cmds sdimg
.DELETE_ON_ERROR:
.SECONDARY:

all: $(ROM)

$(OBJDIR) $(CSDIR) $(OVDIR):
	mkdir -p $@

# a source of this directory comes before one of the same name in src/ (ff.c)
$(OBJDIR)/%.asm: %.c $(wildcard $(SRCDIR)/*.h) | $(OBJDIR)
	python3 tools/negidx.py $<
	$(CC) $(CFLAGS) -S -o $@ $<

$(OBJDIR)/%.asm: $(SRCDIR)/%.c $(wildcard $(SRCDIR)/*.h) | $(OBJDIR)
	python3 tools/negidx.py $<
	$(CC) $(CFLAGS) -S -o $@ $<

$(OBJDIR)/%.asm: $(USERDIR)/%.c $(wildcard $(SRCDIR)/*.h) | $(OBJDIR)
	python3 tools/negidx.py $<
	$(CC) $(CFLAGS) -S -o $@ $<

$(OBJDIR)/crt0.rel: crt0.s | $(OBJDIR)
	$(AS) -plosgff -o $@ $<

# the compiled stack: every module again, without its functions' statics, and cstack.s with the two pools
# (cscalls.asm: the calls crt0.s makes into C)
$(CSDIR)/cstack.s: $(KASM) cscalls.asm tools/cstack.py | $(CSDIR)
	python3 tools/cstack.py --static-src $(addprefix $(SRCDIR)/,$(addsuffix .c,$(KSRC))) $(addprefix $(USERDIR)/,$(addsuffix .c,$(USRC))) ff.c diskio.c gate.c $(CSDIR) $(KASM) cscalls.asm

# the overlays: the functions of overlays.txt leave the ROM (tools/ovl.py)
$(OVDIR)/ovltab.s: $(CSDIR)/cstack.s overlays.txt tools/ovl.py | $(OVDIR)
	python3 tools/ovl.py overlays.txt $(OVDIR) $(addprefix $(CSDIR)/,$(addsuffix .asm,$(KSRC) $(ASRC) $(USRC)))
$(addprefix $(OVDIR)/,$(addsuffix .asm,$(KSRC) $(ASRC) $(USRC))): $(OVDIR)/ovltab.s

$(OVDIR)/%.rel: $(OVDIR)/%.asm
	$(AS) -plosgff -o $@ $<
$(OVDIR)/ovltab.rel: $(OVDIR)/ovltab.s
	$(AS) -plosgff -o $@ $<
$(CSDIR)/cstack.rel: $(CSDIR)/cstack.s
	$(AS) -plosgff -o $@ $<

$(OBJDIR)/kernel.ihx: $(KRELS)
	$(CC) -mmos6502 --no-std-crt0 --code-loc 0x8000 --xram-loc 0x0200 -Wl-m $(OVLBASE) -o $@ $(KRELS) 2>&1 | \
		grep -v 'internal memory limit is exceeded for OVL' || true
	@test -s $@
	@python3 tools/checkmap.py $(OBJDIR)/kernel.map $(ZPLIMIT)

$(OBJDIR)/font.chr: tools/mkchr.py ../../z80-gb/mbc3a/font.h | $(OBJDIR)
	python3 tools/mkchr.py ../../z80-gb/mbc3a/font.h $@

$(ROM): $(OBJDIR)/kernel.ihx $(OBJDIR)/font.chr tools/mknes.py
	python3 tools/mknes.py $(OBJDIR)/kernel.ihx $(OBJDIR)/kernel.map $(OBJDIR)/font.chr $(OVDIR)/ovl.txt $@

# ---- commands: SDCC, linked at 0x6000 (a bank of the cartridge RAM), their zero page from 0xB4 ----
# The kernel's entries and SDCC's helpers are in the ROM: ksyms.s has their addresses, from the kernel's map,
# so the commands are built for this very kernel. Each command gets its own compiled stack (tools/cstack.py).
UOBJ    = $(OBJDIR)/user
CMDS    = sh hello ls cat echo cp date dd df du free grep head id mkdir mv rm rmdir rsyslog sed sleep tail tee touch uname uniq uptime wc whoami a b vi
# more modules of a command, by its name
XMOD_sh = shmem
# more defines of a command, by its name. vi: the text is what the bank has left (no stack there), the screen
# is the 22 rows over the soft keyboard
# sh: no history for now (task #413): writing /root/history after every command reads about 27 overlays,
# about 9 s in which the screen does not move
DEFS_sh = -DNO_HISTORY
DEFS_vi = -DVI_STACK_RESERVE=0 -DTROWS=21 -DTCOLS=29 -DVI_UNDO_OPT -DVI_NO_NAME
UBINS   = $(addprefix $(UOBJ)/,$(addsuffix .bin,$(CMDS)))
UCFLAGS = -mmos6502 --opt-code-size -Iuser/inc -I$(USERDIR) -I$(SRCDIR) $(DEFS)
LD      = $(SDCCBIN)/sdld6808
LIBDIR  = $(SDCCBIN)/../share/sdcc/lib/mos6502

$(UOBJ):
	mkdir -p $@
$(UOBJ)/ksyms.s: $(OBJDIR)/kernel.ihx exports.txt tools/ksyms.py | $(UOBJ)
	python3 tools/ksyms.py $(OBJDIR)/kernel.map exports.txt $@
$(UOBJ)/ksyms.rel: $(UOBJ)/ksyms.s
	$(AS) -plosgff -o $@ $<
# crt0cmd0: for a main(void), which has no place for argv
$(UOBJ)/crt0cmd0.rel: user/crt0cmd.s | $(UOBJ)
	grep -v '_main_PARM_2' user/crt0cmd.s >$(UOBJ)/crt0cmd0.asm
	$(AS) -plosgff -o $@ $(UOBJ)/crt0cmd0.asm

$(UOBJ)/crt0cmd.rel: user/crt0cmd.s | $(UOBJ)
	$(AS) -plosgff -o $@ $<
$(UOBJ)/%.asm: user/%.c $(wildcard user/inc/*.h) | $(UOBJ)
	python3 tools/negidx.py $<
	$(CC) $(UCFLAGS) $(DEFS_$*) -S -o $@ $<
# a source of user/ is compiled from a copy: "stdio.h" would be found next to it otherwise, not in user/inc/
$(UOBJ)/%.asm: $(USERDIR)/%.c $(wildcard user/inc/*.h) | $(UOBJ)
	mkdir -p $(UOBJ)/c
	python3 tools/negidx.py $<
	cp $< $(UOBJ)/c/$*.c
	$(CC) $(UCFLAGS) $(DEFS_$*) -S -o $@ $(UOBJ)/c/$*.c
.SECONDEXPANSION:
$(UOBJ)/%.bin: $(UOBJ)/%.asm $$(addprefix $(UOBJ)/,$$(addsuffix .asm,$$(XMOD_$$*))) $(UOBJ)/crt0cmd.rel $(UOBJ)/crt0cmd0.rel $(UOBJ)/ksyms.rel tools/cstack.py tools/mkbin.py
	python3 tools/cstack.py --static-src $(firstword $(wildcard user/$*.c $(USERDIR)/$*.c)) $(UOBJ)/$*.cs \
		$(UOBJ)/$*.asm $(addprefix $(UOBJ)/,$(addsuffix .asm,$(XMOD_$*))) >$(UOBJ)/$*.cs.txt
	mv $(UOBJ)/$*.cs/cstack.s $(UOBJ)/$*.cs/cstack.asm
	for m in $* $(XMOD_$*) cstack; do $(AS) -plosgff -o $(UOBJ)/$*.cs/$$m.rel $(UOBJ)/$*.cs/$$m.asm || exit 1; done
	$(LD) -n -mjwx -i $(UOBJ)/$*.ihx -b _CODE=0x6000 -b ZP=0xB4 -k $(LIBDIR) -l mos6502 \
		$(UOBJ)/crt0cmd$$(grep -q _main_PARM_2 $(UOBJ)/$*.asm || echo 0).rel $(addprefix $(UOBJ)/$*.cs/,$(addsuffix .rel,$* $(XMOD_$*) cstack)) $(UOBJ)/ksyms.rel -e
	python3 tools/mkbin.py $(UOBJ)/$*.ihx $(UOBJ)/$*.map $@

cmds: $(ROM) $(UBINS)

# the SD card of the emulator: a FAT16 image of 16MB with the commands in /bin
SDIMG = $(OBJDIR)/sd.img
$(SDIMG): Makefile $(UBINS) | $(OBJDIR)
	dd if=/dev/zero of=$@ bs=1024 count=16384 status=none
	mkfs.fat -F 16 $@ >/dev/null
	mmd -i $@ ::/bin ::/etc ::/var ::/var/log ::/root
	mcopy -i $@ $(UBINS) ::/bin/

sdimg: $(ROM) $(SDIMG)

run: $(ROM) $(SDIMG)
	python3 tools/run.py $(ROM) --sd $(SDIMG)

size: $(OBJDIR)/kernel.ihx
	@python3 tools/checkmap.py $(OBJDIR)/kernel.map

# every overlay in use, then the shell's prompt (a command is loaded and runs), then the disk image checked from here
selftest:
	$(MAKE) SELFTEST=1 selftest1
selftest1: $(ROM) $(SDIMG)
	$(MAKE) SELFTEST=1 -B $(SDIMG) >/dev/null
	TZ_UNTIL_MAX=30000 python3 tools/run.py $(ROM) --sd $(SDIMG) --map $(OBJDIR)/kernel.map --headless --until "]# " | tee $(OBJDIR)/selftest.log
	mtype -i $(SDIMG) ::/t1/b.txt
	mtype -i $(SDIMG) ::/var/log/message
	mdir -i $(SDIMG) ::/ | grep -c -i '^root ' | grep -q '^0$$'
	grep -q '^stat 0 size 10$$' $(OBJDIR)/selftest.log
	test "`mtype -i $(SDIMG) ::/t1/b.txt`" = "hello NES"
	@echo "selftest: PASS"

clean:
	rm -rf $(OBJDIR) $(ROM)
