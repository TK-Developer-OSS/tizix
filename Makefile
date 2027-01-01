#===================================================================
# tizix - top-level dispatcher
#   実体は arch/$(ARCH)/Makefile。ここでは ARCH= の解決と委譲のみ行う
#   (ARCH ごとにツールチェイン/ビルド手順が全く異なるため、共通ロジックを
#    ここに書かない。z80 系(sdcc)の共通部分は arch/common-sdcc.mk)。
#   ARCH=z80-z80pack (既定, cpmsim) / z80-tkboard (実機ROM) / x86-ia16 / x86-i386 /
#        m68k-mega / esp32-wroom-32e / z80-gb (Game Boy, DEVICE=mbc3a)
#   例: make ARCH=z80-tkboard / make ARCH=x86-ia16 run
#===================================================================
ARCH ?= z80-z80pack

# ./configure(#73、リリース版ツリー)が書くツールの場所。無ければ PATH 任せ。
-include config.mk

.DEFAULT_GOAL := all

.PHONY: all sims tzemu
all:
	$(MAKE) -C arch/$(ARCH) ARCH=$(ARCH) all

# cpmsim and receive: built from the original z80pack 1.37 (git clone --branch 1.37 https://github.com/udo-munk/z80pack)
#   and put in arch/z80-z80pack.  cpmsim starts `receive` from ./ or PATH, and without it ends with SIGQUIT.
#   The place: ./configure --with-z80pack=DIR, or make sims Z80PACK_DIR=DIR.
sims:
	@test -n "$(Z80PACK_DIR)" || { echo "Z80PACK_DIR is not set (./configure --with-z80pack=DIR or make sims Z80PACK_DIR=DIR)"; exit 1; }
	$(MAKE) -C $(Z80PACK_DIR)/cpmsim/srcsim
	$(MAKE) -C $(Z80PACK_DIR)/cpmsim/srctools receive
	cp $(Z80PACK_DIR)/cpmsim/cpmsim arch/z80-z80pack/cpmsim
	cp $(Z80PACK_DIR)/cpmsim/srctools/receive arch/z80-z80pack/receive

# tzemu-system-z80: our own emulator of the homebrew board (docs/tzemu.md).  Its source is the git submodule tzemu/.
#   Built there when setup.sh has not run to its end yet, and put in arch/z80-tkboard.  After an update of the submodule
#   remove tzemu/work first: setup.sh does not copy its files into a QEMU tree that is already there.
#   A tree without the submodule (an archive, for example) gets a clone from GitHub instead.
TZEMU_DIR ?= tzemu
TZEMU_URL ?= https://github.com/TK-Developer-OSS/tzemu.git
tzemu:
	test -f $(TZEMU_DIR)/setup.sh || git submodule update --init $(TZEMU_DIR) || git clone $(TZEMU_URL) $(TZEMU_DIR)
	test -x $(TZEMU_DIR)/work/build/tzemu-system-z80 || $(TZEMU_DIR)/setup.sh
	cp $(TZEMU_DIR)/work/build/tzemu-system-z80 arch/z80-tkboard/tzemu-system-z80

# 下の「何でも委譲」に Makefile 自身と config.mk を拾わせない。
Makefile config.mk: ;

# all 以外の全ゴール(clean/disk/user/install/run/test/size/…)は
# そのまま arch/$(ARCH)/Makefile へ委譲する。
%:
	$(MAKE) -C arch/$(ARCH) ARCH=$(ARCH) $@
