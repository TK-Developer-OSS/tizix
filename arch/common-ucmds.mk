# arch/common-ucmds.mk -- the external commands (shared user/<cmd>.c) of the gcc ports: read by common-gcc.mk and the x86
# Makefiles.  The lists are in packages.mk; an ARCH sets PACKAGES / PKG_EXCLUDE before the include.
# Unless it does, it gets what these ports have always had: MINIMAL and the base part of CORE.
PACKAGES    ?= MINIMAL CORE
PKG_EXCLUDE ?= $(PKG_CORE_MORE)
include $(dir $(lastword $(MAKEFILE_LIST)))packages.mk
UCMDS_BASE = $(filter-out $(PKG_NOT_GCC),$(PKG_SEL))
