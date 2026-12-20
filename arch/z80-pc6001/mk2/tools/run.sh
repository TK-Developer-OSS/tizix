#!/bin/sh
# run.sh [TAPE.P6] - run the tizix tape on MAME as a PC-6001mkII in its own window (needs an X display: DISPLAY).
# ROMs: our own stand-ins in ~/mame/roms/pc6001mk2 (made here by tools/mkroms.py when missing); MAME warns about wrong
# checksums, which is expected.  The tape gives 100 bytes a second: the kernel takes about 4 minutes and each command
# about one pass of the tape (11 minutes); F10 (MAME's throttle on / off) goes faster.  Wait for the [/root]# prompt
# before typing.  Letters come in upper case; SHIFT (or CAPS) gives lower case.  F1-F5 = | > < { }, SHIFT F1-F5 =
# \ ~ ` _ Ctrl+C (MAME's keyboard has no keys for them).  MAME runs at the lowest priority (nice -n 19).
cd "$(dirname "$0")/.." || exit 1
MAME=${MAME:-mame}
# light by default (no sound, the software renderer); MAME_OPTS="" for the full setup.  No -natural here: MAME's
# PC-6001 natural keyboard has no lower case and no Enter (and sends Esc as RETURN).  The sub CPU scans the keys about
# 250 times a second, so even a one-frame press (as through VNC) is seen.
MAME_OPTS=${MAME_OPTS-"-sound none -video soft"}
TAPE=${1:-disks/tizix.p6}
command -v "$MAME" >/dev/null || { echo "run.sh: no MAME (set MAME)"; exit 1; }
[ -n "$DISPLAY" ] || { echo "run.sh: no DISPLAY (MAME needs a window)"; exit 1; }
[ -f "$HOME/mame/roms/pc6001mk2/basicrom.62" ] || python3 tools/mkroms.py "$HOME/mame/roms/pc6001mk2" || exit 1
nice -n 19 "$MAME" pc6001mk2 -rompath "$HOME/mame/roms" -window -nomaximize -skip_gameinfo $MAME_OPTS -cart2 "$TAPE"
