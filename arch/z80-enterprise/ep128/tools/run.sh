#!/bin/sh
# run.sh DISK - run the disk image on MAME as an Enterprise 128 with the EXDOS card, in its own window (needs DISPLAY).
# tizix boots from the disk by itself (our stand-in ROMs, made by tools/mkroms.py when missing).  The host keys stand
# for the Enterprise keys at the same place; Shift + \ = |.  The built-in joystick is the cursor keys.
# The disk is copied first, so the built image is never changed.  MAME runs at the lowest priority (nice -n 19).
cd "$(dirname "$0")/.." || exit 1
MAME=${MAME:-mame}
# light by default (no sound, the software renderer) and the natural keyboard (keys arrive as characters, so a
# press shorter than a frame, as through VNC, is not lost); MAME_OPTS="" for the full setup
MAME_OPTS=${MAME_OPTS-"-sound none -video soft -natural"}
command -v "$MAME" >/dev/null || { echo "run.sh: no MAME (set MAME)"; exit 1; }
[ -n "$DISPLAY" ] || { echo "run.sh: no DISPLAY (MAME needs a window)"; exit 1; }
[ -f "$HOME/mame/roms/ep128/exdos13.rom" ] || python3 tools/mkroms.py "$HOME/mame/roms/ep128" || exit 1
T=$(mktemp -d)
cp "$1" "$T/ep.img"
nice -n 19 "$MAME" ep128 -rompath "$HOME/mame/roms" -exp exdos -window -nomaximize -skip_gameinfo $MAME_OPTS -flop "$T/ep.img"
rm -rf "$T"
