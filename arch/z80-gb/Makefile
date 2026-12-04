# ARCH=z80-gb: the Game Boy line (Sharp SM83, a Z80 relative; SDCC -msm83).
#   make ARCH=z80-gb [DEVICE=mbc3a] [all|clean|run|...]
# DEVICE picks the cartridge (a directory next to this Makefile), default mbc3a:
#   MouseBiteLabs MBC3 Type A board, M29F160 2MB flash, 32KB SRAM, RTC, donor MBC3A. Runs on MAME.
# "mcp3a" is accepted as another spelling of mbc3a.
DEVICE ?= mbc3a
ifeq ($(DEVICE),mcp3a)
override DEVICE := mbc3a
endif
DIR = $(DEVICE)
.DEFAULT_GOAL := all
.PHONY: all check
Makefile: ;
check:
	@test -f $(DIR)/Makefile || { echo "z80-gb: no device '$(DEVICE)' (have: $$(ls -d */ | tr -d / | tr '\n' ' '))"; exit 1; }
all: check
	$(MAKE) -C $(DIR) ARCH=z80-gb all
%: check
	$(MAKE) -C $(DIR) ARCH=z80-gb $@
