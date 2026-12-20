#!/bin/sh
# run.sh [DISK] - run the tizix disk on MAME as an X1turbo in its own window (needs an X display: DISPLAY).
# ROMs: our own stand-ins in ~/mame/roms/x1turbo (made here by tools/mkroms.py when missing); MAME warns about wrong
# checksums, which is expected.  Wait for the [/root]# prompt before typing.  Scroll Lock switches between the X1
# keyboard and MAME's own keys (Tab = menu, Esc = quit).
# The disk is copied first, so the built image is never changed.  MAME runs at the lowest priority (nice -n 19).
cd "$(dirname "$0")/.." || exit 1
MAME=${MAME:-mame}
# light by default (no sound, the software renderer) and the natural keyboard (keys arrive as characters, so a
# press shorter than a frame, as through VNC, is not lost); MAME_OPTS="" for the full setup
MAME_OPTS=${MAME_OPTS-"-sound none -video soft -natural"}
DISK=${1:-disks/tizix.2d}
command -v "$MAME" >/dev/null || { echo "run.sh: no MAME (set MAME)"; exit 1; }
[ -n "$DISPLAY" ] || { echo "run.sh: no DISPLAY (MAME needs a window)"; exit 1; }
[ -f "$HOME/mame/roms/x1turbo/ipl.x1t" ] || python3 tools/mkroms.py "$HOME/mame/roms/x1turbo" || exit 1
T=$(mktemp -d)
cp "$DISK" "$T/x1.2d"
nice -n 19 "$MAME" x1turbo -rompath "$HOME/mame/roms" -window -nomaximize -skip_gameinfo $MAME_OPTS -flop1 "$T/x1.2d"
rm -rf "$T"
