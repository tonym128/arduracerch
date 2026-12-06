#!/usr/bin/env bash
# ESP32 build for CHGame ports (default board: LilyGO TTGO T-Display).
#
# Usage: ./build_esp32.sh [sketch-dir]
#
#   sketch-dir  directory holding <name>.ino (default: ArduRacerCH_esp32)
#
# The sketch pulls the game in as text and the chgame-esp32-shim provides
# everything hardware-side. The shim is a standard arduino-cli library: its
# library.properties marks it esp32-only and its sources live in src/ (so
# arduino-cli compiles them recursively and puts src/ on the include path,
# which is where the game's `#include <CHGame.h>` resolves). Note the flag is
# --library (one library's root folder), NOT --libraries (a folder *of*
# libraries, which would scan the shim's subdirs instead).
#
# Board overrides:
#   CHGAME_FQBN   FQBN to compile for (default esp32:esp32:lilygo_t_display)
#
# Output: build/esp32/<name>/<name>.ino.bin (+ .elf for debugging)
set -euo pipefail
cd "$(dirname "$0")"

SKETCH_DIR="${1:-ArduRacerCH_esp32}"
SHIM_DIR="chgame-esp32-shim"
FQBN="${CHGAME_FQBN:-esp32:esp32:lilygo_t_display}"
NAME="$(basename "$SKETCH_DIR")"
OUT="build/esp32/$NAME"

command -v arduino-cli >/dev/null || { echo "arduino-cli not found" >&2; exit 1; }
[ -d "$SKETCH_DIR" ] || { echo "sketch dir not found: $SKETCH_DIR" >&2; exit 1; }
[ -f "$SKETCH_DIR/$NAME.ino" ] || { echo "missing $SKETCH_DIR/$NAME.ino" >&2; exit 1; }
[ -d "$SHIM_DIR/src" ] || { echo "missing $SHIM_DIR/src (shim sources)" >&2; exit 1; }

arduino-cli compile \
    --fqbn "$FQBN" \
    --library "$SHIM_DIR" \
    --build-path "$OUT" \
    --warnings default \
    "$SKETCH_DIR"

echo
echo "bin: $OUT/$NAME.ino.bin"
echo "elf: $OUT/$NAME.ino.elf"