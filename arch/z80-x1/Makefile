# ARCH=z80-x1: the Sharp X1 line (Z80 only).
#   make ARCH=z80-x1 [DEVICE=x1turbo] [all|clean|run|...]
# DEVICE picks the machine (a directory next to this Makefile), default x1turbo:
#   X1turbo: 64KB RAM, built-in Z80 CTC (the timer), 2D floppy (MB8877) boot via the IPL ROM.
DEVICE ?= x1turbo
DIR = $(DEVICE)
.DEFAULT_GOAL := all
.PHONY: all check
Makefile: ;
check:
	@test -f $(DIR)/Makefile || { echo "z80-x1: no device '$(DEVICE)'"; exit 1; }
all: check
	$(MAKE) -C $(DIR) ARCH=z80-x1 all
%: check
	$(MAKE) -C $(DIR) ARCH=z80-x1 $@
