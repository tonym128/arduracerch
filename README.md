# ARDURACER CH

![cover](media/cover.png)

A top-down drift time-trial racer for the **CHGame** handheld — reimagining [ArduRacerFx](https://github.com/tonym128/ArduRacerFx) with all **20 original circuits** and **Dev Times**, 4 scenic 16-color biomes, an SRAM-resident tile engine, 2D drift/skid physics with Mini-Turbo boosts, holographic Ghost Car, and 4-stat Garage Tuning.

- **Play online in your browser**: <https://tonym128.github.io/arduracerch/>
- **Download `.chgame` cart** (Rev0 & Rev1): [`download/ArduRacerCH.chgame`](download/ArduRacerCH.chgame)

## Features

- **20 Circuits & Dev Times** across **4 Scenic 16-Color Biomes**: *Emerald Circuit*, *Sunset Canyon*, *Midnight Neon*, and *Alpine Frost*.
- **SRAM-Resident (`RAMFUNC`) Tile Renderer**: 9 base 32×32 4-bit tiles transformed via symmetry into all 24 track/scenery tiles, powering 64×64 racing and a continuous zoom-in intro.
- **2D Arcade Drift & Skid Physics**: fixed-point forward/lateral slip, **B + Steer Power Drifting**, **Tier 1 (Gold)** & **Tier 2 (Cyan)** Mini-Turbo boosts, and pixel-accurate **3-surface physics** (Asphalt, Rumble Kerbs, Off-Road).
- **32-Angle F1 Car Sprite**, persistent tire skid marks, smoke/spark/dirt/nitro particles, velocity look-ahead camera, interpolated **Ghost Car**, live checkpoint split deltas, **4-Stat Garage Tuning**, Trophy Room, chiptune music, and flash saves.

## Build from Source

Requires `arduino-cli` with the `CHGame:ch32v` board package:

```sh
./build.sh
```

Outputs `build/rev0/ArduRacerCH.ino.bin`, `build/rev1/ArduRacerCH.ino.bin`, and `download/ArduRacerCH.chgame`.

## License

MIT License — see [LICENSE](LICENSE) (same license as ArduRacerFx). Third-party runtime & emulator notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
