# ARCH=z80-pc6001: the NEC PC-6001 line (Z80 only).
#   make ARCH=z80-pc6001 [DEVICE=mk2] [all|clean|run|...]
# DEVICE picks the machine (a directory next to this Makefile), default mk2:
#   PC-6001mkII / PC-6601: 64KB RAM, the sub CPU timer and keys, PC-6031 type intelligent floppy (2 drives).
DEVICE ?= mk2
DIR = $(DEVICE)
.DEFAULT_GOAL := all
.PHONY: all check
Makefile: ;
check:
	@test -f $(DIR)/Makefile || { echo "z80-pc6001: no device '$(DEVICE)'"; exit 1; }
all: check
	$(MAKE) -C $(DIR) ARCH=z80-pc6001 all
%: check
	$(MAKE) -C $(DIR) ARCH=z80-pc6001 $@
