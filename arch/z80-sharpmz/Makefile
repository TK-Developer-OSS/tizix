# ARCH=z80-sharpmz: the Sharp MZ line (Z80 only).
#   make ARCH=z80-sharpmz [DEVICE=mz700] [all|clean|run|...]
# DEVICE picks the machine (a directory next to this Makefile), default mz700:
#   MZ-700, 64KB RAM, tape boot (monitor 1Z-013A) + MZ-1E05 floppy for the file system.
DEVICE ?= mz700
DIR = $(DEVICE)
.DEFAULT_GOAL := all
.PHONY: all check
Makefile: ;
check:
	@test -f $(DIR)/Makefile || { echo "z80-sharpmz: no device '$(DEVICE)'"; exit 1; }
all: check
	$(MAKE) -C $(DIR) ARCH=z80-sharpmz all
%: check
	$(MAKE) -C $(DIR) ARCH=z80-sharpmz $@
