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

.PHONY: all sims
all:
	$(MAKE) -C arch/$(ARCH) ARCH=$(ARCH) all

# cpmsim and receive: built from the original z80pack 1.37 (git clone --branch 1.37 https://github.com/udo-munk/z80pack)
#   and put in arch/z80-z80pack.  cpmsim starts `receive` from ./ or PATH, and without it ends with SIGQUIT.
#   The place: ./configure --with-z80pack=DIR, or make sims Z80PACK_DIR=DIR.
# z80boardsim: the simulator of the homebrew board, our own machine on z80pack's Z80 core.  It is not in z80pack, so it is
#   built only when there is a tree with it (--with-z80boardsim=DIR, or make sims Z80BOARDSIM_DIR=DIR).
Z80BOARDSIM_DIR ?= $(if $(wildcard $(Z80PACK_DIR)/z80boardsim/srcsim),$(Z80PACK_DIR))
sims:
	@test -n "$(Z80PACK_DIR)" || { echo "Z80PACK_DIR is not set (./configure --with-z80pack=DIR or make sims Z80PACK_DIR=DIR)"; exit 1; }
	$(MAKE) -C $(Z80PACK_DIR)/cpmsim/srcsim
	$(MAKE) -C $(Z80PACK_DIR)/cpmsim/srctools receive
	cp $(Z80PACK_DIR)/cpmsim/cpmsim arch/z80-z80pack/cpmsim
	cp $(Z80PACK_DIR)/cpmsim/srctools/receive arch/z80-z80pack/receive
ifneq ($(strip $(Z80BOARDSIM_DIR)),)
	$(MAKE) -C $(Z80BOARDSIM_DIR)/z80boardsim/srcsim
	cp $(Z80BOARDSIM_DIR)/z80boardsim/z80boardsim arch/z80-tkboard/z80boardsim
else
	@echo "z80boardsim: skipped (no tree with it; only the simulator tests of z80-tkboard need it)"
endif

# 下の「何でも委譲」に Makefile 自身と config.mk を拾わせない。
Makefile config.mk: ;

# all 以外の全ゴール(clean/disk/user/install/run/test/size/…)は
# そのまま arch/$(ARCH)/Makefile へ委譲する。
%:
	$(MAKE) -C arch/$(ARCH) ARCH=$(ARCH) $@
