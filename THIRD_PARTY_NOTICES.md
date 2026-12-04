# Third-party notices

**ARDURACER CH** is licensed under the MIT License (see [LICENSE](LICENSE)).
The compiled game binaries and web emulator also include the following third-party
open-source components, which remain under their own licenses:

| Component | Source | License |
| --- | --- | --- |
| CHGame library (boot, buttons, audio, saves) | CHGame board package `CHGame:ch32v` 0.4.1, `libraries/CHGame`, Copyright 2026 bateske | Apache License 2.0 |
| CHGfx graphics library | same package, `libraries/CHGfx`, Copyright 2026 bateske | MIT |
| Board support, startup code and CH32 peripheral drivers | same package, `cores/arduino` and `system/` | MIT |
| Arduino core API files (`HardwareSerial`, `Print`, `Stream`, `WString`, `abi.cpp`, `wiring_*`) | same package, `cores/arduino`, derived from Arduino core | GNU Lesser General Public License 2.1 or later |
| C and C++ runtime | `riscv-none-embed-gcc` 8.2.0 with newlib-nano | GCC Runtime Library Exception; newlib BSD-style licenses |
| CHGame Web Emulator (`emu/CHGame_Emulator.*`) | `chgame_emulator`, Copyright 2026 joyrider3774 (<https://github.com/joyrider3774/chgame_emulator>) | MIT |
| SDL3 (linked into the web emulator) | Simple DirectMedia Layer 3.4.2 (<https://libsdl.org>) | zlib License |

The full license texts for the CHGame board package are available at
<https://github.com/bateske/CHGame>.
