#!/usr/bin/env python3
"""Packs dist/ArduRacerCH.chgame (spec v1): info.json, rev0 + rev1 binaries, and cover.png.
Run ./build.sh first."""
import json, os, zipfile, datetime

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GID  = "arduracerch"
URL  = "https://tonym128.github.io/arduracerch/"
DESC = (
    "Reimagined top-down drift time-trial racer for CHGame featuring all 20 circuits "
    "and Dev Times from ArduRacerFx across 4 scenic 16-color biomes (Emerald Circuit, "
    "Sunset Canyon, Midnight Neon, Alpine Frost). Powered by an SRAM-resident scaled "
    "tile renderer, 32-angle F1 car sprites, true 2D drift/skid physics with Tier 1 & 2 "
    "Mini-Turbo boosts, pixel-accurate 3-surface detection, persistent tire skid marks, "
    "holographic Time-Trial Ghost car, live checkpoint split deltas, 4-stat Garage "
    "Tuning, Trophy Room, and flash saves."
)

def load_bin(board):
    path = os.path.join(ROOT, "build", board, "ArduRacerCH.ino.bin")
    with open(path, "rb") as f:
        b = f.read()
    if len(b) % 4:
        b += b"\xff" * (4 - len(b) % 4)
    assert len(b) <= 50432, f"{board} binary too large for save pages: {len(b)} > 50432"
    return b

def main():
    game = {
        "id": GID,
        "title": "ARDURACER CH",
        "version": "1.0",
        "author": "Tony Mamacos",
        "description": DESC,
        "genre": "Racing",
        "url": URL,
        "license": "MIT",
        "buttons": [
            {"control": "LEFT",   "action": "Steer left / Counter-steer; menus: adjust / tune"},
            {"control": "RIGHT",  "action": "Steer right / Counter-steer; menus: adjust"},
            {"control": "UP",     "action": "Menus: up / next stage"},
            {"control": "DOWN",   "action": "Menus: down / previous stage"},
            {"control": "A",      "action": "Accelerate; menus: select / race"},
            {"control": "B",      "action": "Brake / Hold + Steer to Power Drift; menus: back"},
            {"control": "SELECT", "action": "Toggle live minimap during race"},
            {"control": "START",  "action": "Pause (hold 3 s to return to CHGame menu)"},
        ],
        "binaries": [
            {"device": "rev0", "filename": GID + "/rev0.bin"},
            {"device": "rev1", "filename": GID + "/rev1.bin"},
        ],
        "cartImage": GID + "/cover.png",
    }
    info = {
        "schemaVersion": 1,
        "title": "ARDURACER CH",
        "version": "1.0",
        "author": "Tony Mamacos",
        "description": DESC,
        "date": datetime.date.today().isoformat(),
        "url": URL,
        "license": "MIT",
        "launch": GID,
        "games": [game],
        "menu": {"cover": GID + "/cover.png"},
    }
    os.makedirs(os.path.join(ROOT, "dist"), exist_ok=True)
    out = os.path.join(ROOT, "dist", "ArduRacerCH.chgame")
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("info.json", json.dumps(info, indent=2))
        for b in ("rev0", "rev1"):
            z.writestr(f"{GID}/{b}.bin", load_bin(b))
        z.write(os.path.join(ROOT, "media", "cover.png"), f"{GID}/cover.png")
    print(f"Wrote {out} ({os.path.getsize(out)} bytes)")

if __name__ == "__main__":
    main()
