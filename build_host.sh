#!/bin/sh
# Builds the host test harness for a CHGame port: runs the game off-target
# (no hardware) with a virtual clock, and dumps its frames as PNGs.
#
# Usage: ./build_host.sh [game-dir]     (default: ArduRacerCH)
#   The game dir must contain the .ino; the harness includes it unchanged.
#
# The harness lives in chgame-esp32-shim/host/ and is shared by every port;
# only the game directory and the REEL define change here.
set -e
cd "$(dirname "$0")"

GAME_DIR="${1:-ArduRacerCH}"
GAME_INO="$(ls "$GAME_DIR"/*.ino | head -1)"
[ -n "$GAME_INO" ] || { echo "no .ino in $GAME_DIR" >&2; exit 1; }
GAME_NAME="$(basename "$GAME_DIR")"

OUT="build/host/$GAME_NAME"
mkdir -p "$OUT"

# ARDURACER_REEL turns on the game's built-in autopilot (reelDirector()),
# so the run needs no button script. Games without it: drop the -D and
# script input through chgame.injected instead (see PORTING.md).
SHIM=chgame-esp32-shim
GAME_REL="$(realpath --relative-to="$SHIM/host" "$GAME_INO")"
# -Wno-misleading-indentation: the game .ino is included byte-for-byte (that
# is the point of the harness), and its style predates this flag.
g++ -std=c++17 -O2 -g -Wall -Wextra -Wno-misleading-indentation \
    -DCHGAME_HOST -DARDURACER_REEL \
    -DCHGAME_GAME_H="\"$GAME_REL\"" \
    -I"$SHIM/src" -I"$SHIM/host" \
    -o "$OUT/harness" \
    "$SHIM/host/harness.cpp" \
    "$SHIM/host/CHGfx_host.cpp" \
    "$SHIM/src/CHGfx_draw.cpp" \
    "$SHIM/src/CHGfx_extras.cpp" \
    "$SHIM/src/CHGfx_palette.cpp" \
    "$SHIM/src/CHGfx_textfx.cpp" \
    "$SHIM/src/shim/Input.cpp" \
    "$SHIM/src/shim/Audio.cpp" \
    "$SHIM/src/shim/Save.cpp"

echo "built: $OUT/harness"
echo "run:   $OUT/harness --frames 1500 --out $OUT"