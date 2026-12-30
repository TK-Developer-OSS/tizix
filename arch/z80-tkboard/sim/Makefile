# z80boardsim - the simulator of the homebrew Z80 board
#
#   make Z80PACK_DIR=DIR        (or `make sims` at the top)
#
# The files here came from z80sim of z80pack 1.37 (MIT, see LICENSE here).  The Z80 core (z80core/) and the terminal
# code (iodevices/) are used from the original z80pack 1.37 as they are.
ROOTDIR     = $(abspath ../../..)
-include $(ROOTDIR)/config.mk
OBJDIR      = $(ROOTDIR)/build/arch/z80-tkboard/sim
SIM         = ../z80boardsim
CORE        = $(Z80PACK_DIR)/z80core
IODEV       = $(Z80PACK_DIR)/iodevices

ifeq ($(wildcard $(CORE)/sim1.c),)
$(error Z80PACK_DIR=$(Z80PACK_DIR) is not a z80pack 1.37 tree (make Z80PACK_DIR=DIR))
endif

OBJS = $(addprefix $(OBJDIR)/, config.o disas.o iosim.o memory.o simctl.o tztrace.o \
         sim0.o sim1.o sim1a.o sim2.o sim3.o sim4.o sim5.o sim6.o sim7.o simfun.o simglb.o simint.o unix_terminal.o)

VPATH  = $(CORE) $(IODEV)
CC     = gcc
CFLAGS = -O3 -Wall -Wextra -U_FORTIFY_SOURCE -iquote . -I$(CORE) -I$(IODEV)

$(SIM): $(OBJS)
	$(CC) $(OBJS) -o $@

$(OBJDIR)/%.o: %.c Makefile | $(OBJDIR)
	$(CC) $(CFLAGS) -MMD -MP -c -o $@ $<

$(OBJDIR):
	mkdir -p $@

clean:
	rm -rf $(OBJDIR) $(SIM)

.PHONY: clean
-include $(OBJS:.o=.d)
