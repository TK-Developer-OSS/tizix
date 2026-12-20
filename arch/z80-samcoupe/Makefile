# ARCH=z80-samcoupe: the SAM Coupe (Z80).
#   make ARCH=z80-samcoupe [DEVICE=samcoupe] [all|clean|run|...]
# DEVICE picks the machine (a directory next to this Makefile), default samcoupe:
#   SAM Coupe, 512KB RAM, WD1772 floppy (3.5" 800KB), runs on MAME with our own stand-in ROM.
DEVICE ?= samcoupe
DIR = $(DEVICE)
.DEFAULT_GOAL := all
.PHONY: all check
Makefile: ;
check:
	@test -f $(DIR)/Makefile || { echo "z80-samcoupe: no device '$(DEVICE)'"; exit 1; }
all: check
	$(MAKE) -C $(DIR) ARCH=z80-samcoupe all
%: check
	$(MAKE) -C $(DIR) ARCH=z80-samcoupe $@
