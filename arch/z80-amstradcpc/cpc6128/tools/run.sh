#!/bin/sh
# run.sh DISK - run the disk image on MAME as a CPC 6128 in its own window (needs an X display: DISPLAY).
# |CPM is typed for you at the BASIC prompt and tizix boots from the disk; do not press keys until the [/root]# prompt.
# The natural keyboard (MAME_OPTS) types the character of the host key.  With MAME_OPTS="" the host keys stand for the
# CPC keys at the same place, so the symbols are the ones printed on a CPC: Shift + 6 = &, Shift + 2 = ", the key right
# of P = @ (Shift: |).  Ctrl + C = Break.  Scroll Lock switches between the CPC keyboard and MAME's own keys (Tab = menu,
# Esc = quit).
# MAME = the binary (default mame); it needs cpc6128.rom and cpcados.rom on its rompath (see
# python/test_z80_amstradcpc.py).  Caprice32 also runs the disk (cap32 -a "|cpm<Enter>" DISK), but it releases the
# wrong key when Shift goes up before a shifted key, which leaves a CPC key held down.
# The disk is copied first, so the repository's image is never changed.  MAME runs at the lowest priority (nice -n 19).
MAME=${MAME:-mame}
# light by default (no sound, the software renderer) and the natural keyboard (keys arrive as characters, so a
# press shorter than a frame, as through VNC, is not lost); MAME_OPTS="" for the full setup
MAME_OPTS=${MAME_OPTS-"-sound none -video soft -natural"}
command -v "$MAME" >/dev/null || { echo "run.sh: no MAME (set MAME)"; exit 1; }
[ -n "$DISPLAY" ] || { echo "run.sh: no DISPLAY (MAME needs a window)"; exit 1; }
T=$(mktemp -d)
cp "$1" "$T/cpc.dsk"
nice -n 19 "$MAME" cpc6128 -window -nomaximize -skip_gameinfo $MAME_OPTS -flop1 "$T/cpc.dsk" -autoboot_command '|cpm\n' -autoboot_delay 3
rm -rf "$T"
