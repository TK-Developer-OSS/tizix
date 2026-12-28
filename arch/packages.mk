# arch/packages.mk - which commands go on the disk, by package.
#
#   In the Makefile of an ARCH (before it includes common-sdcc.mk / common-gcc.mk):
#       PACKAGES    = MINIMAL CORE NET      the packages on its disk
#       PKG_EXCLUDE = $(PKG_CORE_MORE)      commands to leave out of them (no room, no hardware)
#   or for one build:  make ARCH=z80-z80pack PACKAGES="MINIMAL CORE"
#
#   MINIMAL  the shell, the system tools and the programs the regression tests use.  Always needed.
#   CORE     what GNU coreutils has
#   NET      what net-tools and bind-utils have, and the programs that use the network link
#
#   A command is one user/<name>.c.  To add one, put its name in a list here; the Z80 ports also need to know who
#   compiles it (PKG_TZCC / PKG_SDCC below).

# ---- MINIMAL ----
PKG_MINIMAL := sh vi grep sed free history hwclock rsyslog rx hello a b ptx prx \
               date_dbg cp_dbg test1 t2 blk wak calli spawn spawnc xblk ovlmain ovlsub mbtest tzsh

# ---- CORE ----
# CORE_BASE is what every port has had from the start; CORE_MORE is the rest (about 110KB on a Z80 disk).
PKG_CORE_BASE := cat cp date dd df du echo head id ls mkdir mv rm rmdir sleep tail tee touch uname uniq uptime wc whoami
PKG_CORE_MORE := base32 base64 basename cksum comm cut dirname expand expr factor fmt fold join logname md5sum mktemp \
                 nl od paste printf seq sha1sum shuf sort split stat sum tac tr tsort unexpand unlink yes
PKG_CORE := $(PKG_CORE_BASE) $(PKG_CORE_MORE)

# ---- NET ----
PKG_NET_BASE := net telnet nettest tzftp atcli ntpdate wifi
PKG_NET_MORE := ifconfig netstat hostname dig host nslookup
PKG_NET_KNET := ping curl arp nc route          # these ask the TCP/IP stack in the kernel (ESP32)
PKG_NET := $(PKG_NET_BASE) $(PKG_NET_MORE) $(PKG_NET_KNET)

# ---- the result ----
PACKAGES ?= MINIMAL CORE NET
PKG_BAD := $(filter-out MINIMAL CORE NET,$(PACKAGES))
$(if $(strip $(PKG_BAD)),$(error PACKAGES: unknown package "$(PKG_BAD)" (there are MINIMAL CORE NET)))
PKG_SEL := $(filter-out $(PKG_EXCLUDE),$(foreach p,$(PACKAGES),$(PKG_$(p))))

# Z80 ports: SDCC compiles these, tzcc the rest.
PKG_SDCC := hello a b date_dbg rx cp_dbg test1 t2 blk wak ptx prx sh $(PKG_NET_BASE) \
            ifconfig netstat dig host nslookup \
            cksum factor md5sum printf sha1sum stat sum      # 32-bit arithmetic: tzcc has none (user/cuf.h)
PKG_NOT_Z80 := mbtest tzsh $(PKG_NET_KNET)      # gcc ports only
PKG_NOT_GCC := date_dbg cp_dbg test1 t2 blk wak calli spawn spawnc xblk ovlmain ovlsub hwclock \
               net tzftp atcli ntpdate wifi     # Z80 ports only
PKG_ALL := $(PKG_MINIMAL) $(PKG_CORE) $(PKG_NET)
