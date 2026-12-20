# ARCH=z80-enterprise: the Enterprise 64/128 line (Z80).
#   make ARCH=z80-enterprise [DEVICE=ep128] [all|clean|run|...]
# DEVICE picks the machine (a directory next to this Makefile), default ep128:
#   Enterprise 128, 128KB RAM, EXDOS floppy (WD1770, 3.5" 720KB), Nick video, runs on MAME with our own stand-in ROMs.
DEVICE ?= ep128
DIR = $(DEVICE)
.DEFAULT_GOAL := all
.PHONY: all check
Makefile: ;
check:
	@test -f $(DIR)/Makefile || { echo "z80-enterprise: no device '$(DEVICE)'"; exit 1; }
all: check
	$(MAKE) -C $(DIR) ARCH=z80-enterprise all
%: check
	$(MAKE) -C $(DIR) ARCH=z80-enterprise $@
