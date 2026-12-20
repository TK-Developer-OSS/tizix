#!/bin/sh
# run.sh DISK - run the disk image on MAME as a SAM Coupe in its own window (needs an X display: DISPLAY).
# tizix boots from the disk by itself (our stand-in ROM, made by tools/mkroms.py when missing).  The host keys stand
# for the SAM keys at the same place; Ctrl = Symbol (Symbol + / (INV) = |), Left Alt = CTRL.
# The disk is copied first, so the built image is never changed.  MAME runs at the lowest priority (nice -n 19).
cd "$(dirname "$0")/.." || exit 1
MAME=${MAME:-mame}
# light by default (no sound, the software renderer) and the natural keyboard (keys arrive as characters, so a
# press shorter than a frame, as through VNC, is not lost); MAME_OPTS="" for the full setup
MAME_OPTS=${MAME_OPTS-"-sound none -video soft -natural"}
command -v "$MAME" >/dev/null || { echo "run.sh: no MAME (set MAME)"; exit 1; }
[ -n "$DISPLAY" ] || { echo "run.sh: no DISPLAY (MAME needs a window)"; exit 1; }
[ -f "$HOME/mame/roms/samcoupe/rom31.z5" ] || python3 tools/mkroms.py "$HOME/mame/roms/samcoupe" || exit 1
T=$(mktemp -d)
cp "$1" "$T/sam.mgt"
nice -n 19 "$MAME" samcoupe -rompath "$HOME/mame/roms" -window -nomaximize -skip_gameinfo $MAME_OPTS -flop1 "$T/sam.mgt"
rm -rf "$T"
