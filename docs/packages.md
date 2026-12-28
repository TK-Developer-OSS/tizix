# Command packages

What each command does is in [Commands](commands.md).

The commands on the disk of a machine come in three packages.  The lists are in `arch/packages.mk`; the Makefile of each
ARCH says which packages it takes.

| Package | What is in it |
| --- | --- |
| `MINIMAL` | The shell, `vi`, `grep`, `sed`, `free`, `history`, `rsyslog`, `rx` and the programs the regression tests use. |
| `CORE` | What GNU coreutils has.  From the start: `cat cp date dd df du echo head id ls mkdir mv rm rmdir sleep tail tee touch uname uniq uptime wc whoami`.  Newer: `base32 base64 basename cksum comm cut dirname expand expr factor fmt fold join logname md5sum mktemp nl od paste printf seq sha1sum shuf sort split stat sum tac tr tsort unexpand unlink yes`. |
| `NET` | What net-tools and bind-utils have, and the programs that use the network link: `net telnet nettest tzftp atcli ntpdate wifi ifconfig netstat hostname dig host nslookup`.  On the ESP32 also `ping curl arp nc route`, which ask the TCP/IP stack in its kernel. |

## Choosing

In the Makefile of the ARCH, before it includes `common-sdcc.mk` or `common-gcc.mk`:

```make
PACKAGES    ?= MINIMAL CORE NET      # the packages on the disk
PKG_EXCLUDE ?= $(PKG_CORE_MORE)      # commands to leave out of them (no room, no hardware)
```

or for one build:

```sh
make ARCH=z80-z80pack PACKAGES="MINIMAL CORE"
make ARCH=z80-z80pack PKG_EXCLUDE="dig host nslookup"
```

A command that is no longer selected is also taken off an existing disk image (Z80 ports).

| ARCH | Packages |
| --- | --- |
| `z80-z80pack` (4MB hard disk image) | all of `MINIMAL CORE NET` |
| `z80-tkboard` (4MB SD card) | all of `MINIMAL CORE NET` |
| `esp32-wroom-32e` (3MB in the flash) | all of `MINIMAL CORE NET` |
| the others | what they always had: `MINIMAL` and the first part of `CORE`, and `NET` where there is a link |

## Notes for the Z80

- A Z80 command is one or two blocks of 4KB, with its stack in the same blocks, so the buffers are small: `sort`, `tac` and
  `shuf` read a long file several times instead of holding it, and cut lines at 127 characters.
- `expr` and `seq` work with 16-bit numbers.  `expr` also takes `lt le gt ge or and`, because `<`, `>` and `|` mean
  something to the shell.
- tzcc compiles most commands.  The ones that need 32-bit shifts or division (`cksum factor md5sum printf sha1sum stat sum`)
  are compiled by SDCC and share `user/cuf.h`; the others share `user/cu.h`.
- tzcc does not clear an array that has no initializer (it holds 0xFF), and its comparisons have no sign except with 0.
- A pipe goes through the kernel when both sides and its 4KB buffer fit in memory.  Otherwise, and with three or more
  stages, the shell runs one stage after the other through a temporary file in the current directory.
- `dig`, `host` and `nslookup` ask over TCP, because the network link carries nothing else.  Start `net &` first.
  The server is `@SERVER` (dig) or the last argument, then `nameserver` in `/etc/resolv.conf`, then 8.8.8.8.

Not there, because the kernel has nothing for them: `chmod chown ln` (no permissions or links), `env` (no environment),
`true false test` (the shell keeps no exit status), and `ping arp route` on the Z80.

## Tests

`python3 python/test_core.py [NAME...]` runs the newer CORE commands on the simulator and compares them with GNU coreutils
on the host.  The DNS commands ask a small name server in the test itself; nothing leaves the machine.
Set `TIZIX_ARCH` for the machine, for example `TIZIX_ARCH=z80-tkboard`.
