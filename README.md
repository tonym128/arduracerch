# ARDURACER CH

![cover](media/cover.png)

A top-down drift time-trial racer for the **CHGame** handheld — featuring **50 circuits** and **Dev Times** across **10 scenic 16-color biomes** (the 20 [ArduRacerFx](https://github.com/tonym128/ArduRacerFx) classics, 20 new Earth/Cyber tracks with biome twists, and 10 low-gravity Moon stages), an SRAM-resident tile engine, 2D drift/skid physics with Mini-Turbo boosts, holographic Ghost Car, and 4-stat Garage Tuning.

- **Play online in your browser**: <https://tonym128.github.io/arduracerch/>
- **Download `.chgame` cart** (Rev0 & Rev1): [`download/ArduRacerCH.chgame`](download/ArduRacerCH.chgame)

## Features

- **50 Circuits & Dev Times** across **10 Scenic 16-Color Biomes**: *Emerald*, *Canyon*, *Midnight*, *Alpine*, *Volcano* (superheated fast-charge drift), *Coastal* (high-speed slipstream), *Jungle* (slick mud runoff), *Cyber* (overclocked hyper-speed), and *Lunar* & *Darkside* (10 low-gravity Moon tracks).
- **SRAM-Resident (`RAMFUNC`) Tile Renderer**: 9 base 32×32 4-bit tiles transformed via symmetry into all 24 track/scenery tiles, powering 64×64 racing and a continuous zoom-in intro.
- **2D Arcade Drift & Skid Physics**: fixed-point forward/lateral slip, **B + Steer Power Drifting**, **Tier 1 (Gold)** & **Tier 2 (Cyan)** Mini-Turbo boosts, and pixel-accurate **3-surface physics** (Asphalt, Rumble Kerbs, Off-Road).
- **32-Angle F1 Car Sprite**, persistent tire skid marks, smoke/spark/dirt/nitro particles, velocity look-ahead camera, interpolated **Ghost Car**, live checkpoint split deltas, **4-Stat Garage Tuning**, Trophy Room, chiptune music, and flash saves.

## Build from Source

Requires `arduino-cli` with the `CHGame:ch32v` board package:

```sh
./build.sh
```

Outputs `build/rev0/ArduRacerCH.ino.bin`, `build/rev1/ArduRacerCH.ino.bin`, and `download/ArduRacerCH.chgame`.

## ESP32 port

ARDURACER CH also runs on the ESP32 (LilyGO TTGO T-Display, ST7789 135x240)
through the reusable `chgame-esp32-shim`, and on the desktop through a host
test harness — the game source is never modified:

```sh
./build_host.sh     # desktop harness, dumps frames as PNGs (no hardware)
./build_esp32.sh    # ESP32 sketch for arduino-cli
```

See [PORTING.md](PORTING.md) for the full process, panel/touch-pin
configuration, and how to port the next CHGame game.

## License

MIT License — see [LICENSE](LICENSE) (same license as ArduRacerFx). Third-party runtime & emulator notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
