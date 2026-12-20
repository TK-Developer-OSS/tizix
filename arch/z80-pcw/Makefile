# ARCH=z80-pcw: the Amstrad PCW line (Z80).
#   make ARCH=z80-pcw [DEVICE=pcw8256] [all|clean|run|...]
# DEVICE picks the machine (a directory next to this Makefile), default pcw8256:
#   Amstrad PCW8256, 256KB RAM, 3" floppy (uPD765), 720 x 256 bitmap screen, runs on MAME with our own stand-in ROMs.
DEVICE ?= pcw8256
DIR = $(DEVICE)
.DEFAULT_GOAL := all
.PHONY: all check
Makefile: ;
check:
	@test -f $(DIR)/Makefile || { echo "z80-pcw: no device '$(DEVICE)'"; exit 1; }
all: check
	$(MAKE) -C $(DIR) ARCH=z80-pcw all
%: check
	$(MAKE) -C $(DIR) ARCH=z80-pcw $@
