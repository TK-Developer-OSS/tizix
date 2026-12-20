#!/bin/sh
# run.sh [TAPE.WAV] - run the tizix tape on MAME as an MZ-700 in its own window (needs an X display: DISPLAY).
# ROMs: our own stand-ins in ~/mame/roms/mz700 (made here by tools/mkroms.py when missing); MAME warns about wrong
# checksums, which is expected.  tools/tape.lua plays the tape deck: PLAY, the motor, and the rewinds the kernel asks
# for.  Loading the kernel takes about 3 minutes of tape time and each command one pass of the tape (about 2 minutes);
# F10 (MAME's throttle on / off) goes faster.  Wait for the [/root]# prompt before typing.  Letters come in upper case
# as on the MZ-700; SHIFT or ALPHA (F6 in MAME) gives lower case.  MAME runs at the lowest priority (nice -n 19).
cd "$(dirname "$0")/.." || exit 1
MAME=${MAME:-mame}
# light by default (no sound, the software renderer) and the natural keyboard (keys arrive as characters, so a
# press shorter than a frame, as through VNC, is not lost); MAME_OPTS="" for the full setup
MAME_OPTS=${MAME_OPTS-"-sound none -video soft -natural"}
TAPE=${1:-disks/tizix.wav}
command -v "$MAME" >/dev/null || { echo "run.sh: no MAME (set MAME)"; exit 1; }
[ -n "$DISPLAY" ] || { echo "run.sh: no DISPLAY (MAME needs a window)"; exit 1; }
[ -f "$HOME/mame/roms/mz700/1z-013a.rom" ] || python3 tools/mkroms.py "$HOME/mame/roms/mz700" || exit 1
MZ_TFS=$(cat "${TAPE%.wav}.tfs") nice -n 19 "$MAME" mz700 -rompath "$HOME/mame/roms" -window -nomaximize -skip_gameinfo $MAME_OPTS \
    -cass "$TAPE" -autoboot_script tools/tape.lua
