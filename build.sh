#!/bin/sh
# Builds ArduRacerCH for both CHGame boards (rev0 & rev1) and packs download/ArduRacerCH.chgame.
set -e
cd "$(dirname "$0")"
for b in rev0 rev1; do
  arduino-cli compile -b CHGame:ch32v:$b:opt=oslto,rtlib=nano,periph=game,usb=uploadonly \
    --output-dir build/$b ArduRacerCH "$@" 2>&1 | grep -E "error|warning|Sketch uses|Global variables" | sed "s/^/$b: /"
done
python3 tools/package.py
cp dist/ArduRacerCH.chgame download/ArduRacerCH.chgame
