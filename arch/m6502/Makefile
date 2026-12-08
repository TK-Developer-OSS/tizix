# ARCH=m6502: the 6502 line (SDCC -mmos6502).
#   make ARCH=m6502 [DEVICE=nes] [all|clean|run|selftest|...]
# DEVICE picks the machine (a directory next to this Makefile), default nes:
#   NES / Famicom cartridge: 28C256 PRG + 28C256 CHR + 62256 + 74-series logic. Runs on MAME.
DEVICE ?= nes
DIR = $(DEVICE)
.DEFAULT_GOAL := all
.PHONY: all check
Makefile: ;
check:
	@test -f $(DIR)/Makefile || { echo "m6502: no device '$(DEVICE)' (have: $$(ls -d */ | tr -d / | tr '\n' ' '))"; exit 1; }
all: check
	$(MAKE) -C $(DIR) ARCH=m6502 all
%: check
	$(MAKE) -C $(DIR) ARCH=m6502 $@
