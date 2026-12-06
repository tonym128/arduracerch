# Porting CHGame games to ESP32 (and testing them off-target)

This repo ports CHGame handheld games — written for the CH32V CHGame boards
(128x128 4-bpp panel, 8 buttons, piezo buzzer, two flash save pages) — to the
**ESP32** (default target: LilyGO TTGO T-Display, ST7789 135x240), and runs
them **unmodified on the desktop** through a host test harness.

Everything portable lives in `chgame-esp32-shim/`. One port = one small
sketch folder that pulls the game in as text; the shim does the rest.

```
chgame-esp32-shim/
  library.properties      arduino-cli library wrapper (esp32-only)
  src/                    everything arduino-cli compiles for the ESP32
    CHGame.h              the umbrella a game's `#include <CHGame.h>` hits
    CHGfx.h               CHGfx-compatible display API + panel geometry knobs
    CHGfx_internal.h      gfx__paletteTake(), row helpers
    CHGfx_draw.cpp        the real CHGfx drawing primitives, verbatim
    CHGfx_extras.cpp      the real CHGfx extras (sprite4, spans...), verbatim
    CHGfx_palette.cpp     the real CHGfx palette/nearest/sin tables, verbatim
    CHGfx_textfx.cpp      the real CHGfx text effects, verbatim
    CHGfx_font.h          the real built-in 5x7 font, verbatim
    CHGfx_gfxfont.h       the real GFXfont struct, verbatim
    esp32/pins_esp32.h    every hardware knob: display pins, SPI, buzzer, touch table
    esp32/CHGfx_esp32.cpp ST7789 driver + 4 bpp -> RGB565 flush backend
    shim/Input.{h,cpp}    chgame: touch-button input, frame pacing, auto-repeat
    shim/Audio.{h,cpp}    audio:: effect sequencer + music players, LEDC output
    shim/Save.{h,cpp}     save:: two-page CRC'd records, NVS backend
  host/                   desktop harness (never compiled for the ESP32)
    harness.cpp           main(): virtual clock, runs the game, dumps PNGs
    CHGfx_host.cpp        the host flush backend (fb -> RGB565 -> PNG)
    Arduino.h             micros()/millis()/delay() stubs on a virtual clock
ArduRacerCH/              the game, unmodified (its .ino + TrackData.h + Assets.h)
ArduRacerCH_esp32/        the ESP32 sketch wrapper (see "Porting a new game")
build_host.sh             build the host harness for any game dir
build_esp32.sh            build any sketch folder for the ESP32
```

The game sources are **never edited**: the ESP32 sketch includes the `.ino`
as text, and the host harness includes it through `CHGAME_GAME_H`. Both
targets compile the same bytes, so a bug found on the desktop is the same
bug on the hardware.

---

## Quick start (ARDURACER CH)

```sh
./build_host.sh                      # desktop harness for ArduRacerCH/
./build/host/ArduRacerCH/harness --frames 3000 --dump-every 60 --out /tmp/frames
# -> PNGs of every 60th flush; ARDURACER_REEL autopilot drives the car,
#    no button script needed.

./build_esp32.sh                     # ESP32 sketch, default board
./build_esp32.sh MyGame_esp32        # another sketch folder
CHGAME_FQBN=esp32:esp32:xxx ./build_esp32.sh   # other board
```

Both need `arduino-cli` on PATH (esp32 core 3.3.x installed). The host build
needs only `g++`.

---

## Porting a new game — checklist

### 0. Audit what the game uses

Grep the game for the framework surface. This decides how much of the shim
you need:

| Game uses | Covered by the shim? |
|---|---|
| `gfx_*` drawing API, `gfx_text`, built-in font | yes — CHGfx ported verbatim |
| `chgame.pollButtons()/pressed()/repeat()/...` | yes — `shim/Input` |
| `audio::sfx/blip/note/music/melody/...` | yes — `shim/Audio` |
| `save::load/store/buffer/read/write` | yes — `shim/Save` (NVS backend) |
| `RAMFUNC(...)` / `GFX_RAMFUNC` | yes — expands to nothing off-target |
| `gfx_sprite4`, span sprites | yes — CHGfx_extras.cpp verbatim |
| textFx effects | yes — CHGfx_textfx.cpp verbatim |
| direct `gfx_fb[...]` writers | yes — the fb layout is the real one (4 bpp, even x = low nibble) |
| `pal::` (house palette, fades, FX cycling) | **no** — copy `chgame/Palette.{h,cpp}` into `src/` (pure C++, see below) |
| `fmt::` (number formatting) | **no** — copy `chgame/Fmt.{h,cpp}` |
| `dbg::` (debug output) | **no** — copy `chgame/Debug.{h,cpp}` + `Config.h`; check its Arduino.h use |
| `Draw.h` / `Mask.h` / `Fx.h` / `Ease` / `Shake` / `Sizzle` | **no** — all pure C++; copy the `.h`/`.cpp` pairs into `src/` |
| extra fonts (`fonts/CHGfx_Sans12.h` etc.) | **no** — copy the framework's `CHGfx/src/fonts/` dir into `src/fonts/`; they are pure data headers |
| `CHGfx_AdafruitGFX.h` | not needed (no game uses it) |

ARDURACER CH itself uses none of the "no" rows — it is the baseline.

### 1. Create the sketch wrapper

Copy `ArduRacerCH_esp32/` to `<Game>_esp32/` and rename the `.ino` to match
the folder (arduino-cli requires `<folder>/<folder>.ino`). The wrapper is
three lines of substance:

```cpp
#include <CHGame.h>                        // the shim umbrella
#include "../<GameDir>/<Game>.ino"         // the game, unchanged
```

`#include <CHGame.h>` resolves to the shim because arduino-cli puts the
library's `src/` on the include path; the game's quoted includes
(`TrackData.h`, `Assets.h`, ...) resolve relative to the `.ino`'s own
directory, so they keep working.

### 2. Build and run on the host first

```sh
./build_host.sh <GameDir>
```

`build_host.sh` computes `CHGAME_GAME_H` (the game `.ino` path relative to
`host/`) itself — the harness is game-agnostic, one copy serves every port.
If the game has no built-in autopilot, drop `-DARDURACER_REEL` from the
script and script input through `chgame.injected` instead (see "Host
harness" below).

Expected first-round errors, and their usual causes:

- **`'foo' was not declared`** — the game uses a framework header the shim
  doesn't port yet (row "no" in the table above). Copy it in; they're pure
  C++ except `Debug.cpp`'s Arduino.h touchpoints.
- **`RAMFUNC` / `GFX_RAMFUNC` errors** — shouldn't happen; the shim's
  `CHGfx_internal.h` defines them away. If a game defines its own, guard
  them with `#ifdef CHGAME_HOST` or `#if defined(__riscv)`.
- **`micros()`/`delay()` weirdness** — the host `Arduino.h` provides a
  virtual clock; game code that paces itself with `micros()` deltas (like
  ARDURACER CH's 16667 us loop accumulator) runs at simulation speed.

### 3. Build for the ESP32

```sh
./build_esp32.sh <Game>_esp32
```

Output: `build/esp32/<Game>_esp32/<Game>_esp32.ino.bin` (+ `.elf`,
`.merged.bin` for a one-shot flash at 0x0).

### 4. Configure the hardware (`src/esp32/pins_esp32.h`)

All knobs are `-D`-overridable and default to the TTGO T-Display:

| Knob | Default | Notes |
|---|---|---|
| `CHGAME_PIN_TFT_MOSI/SCLK/CS/DC/RST/BL` | 19/18/5/16/23/4 | T-Display wiring. **MOSI is 19, not the variant file's 23** — the lilygo_t_display variant's pins_arduino.h is wrong for this board. |
| `CHGAME_TFT_BL_ON` | 1 | backlight active level |
| `CHGAME_SPI_HZ` | 24 MHz | ST7789 takes ~62.5 MHz; wiring quality decides |
| `CHGAME_PIN_BUZZER` | 25 | passive buzzer via LEDC; `-1` disables audio |
| `CHGAME_TOUCH_BUTTONS` / `CHGAME_TOUCH_COUNT` | 9 entries | the touch-pin table (see below) |
| `CHGAME_TOUCH_THRESHOLD` | 40 | `touchRead()` below this = pressed; tune per PCB |
| `GFX_W` / `GFX_H` | 128/128 | game panel geometry (must be even, multiple of 8) |
| `PANEL_W` / `PANEL_H` | 135/240 | physical panel |
| `GFX_PANEL_X` / `GFX_PANEL_Y` | centred | where the game window sits in the panel |
| `ST7789_COL_OFFSET` / `ST7789_ROW_OFFSET` | 52/40 | ST7789 GRAM origin for 135x240 portrait |

### 5. Test on the device

Flash with `arduino-cli upload` or esptool; the `.merged.bin` writes at 0x0
in one shot. `save::` persists to NVS namespace `"chgame"` (keys
`pageA`/`pageB`), so saves survive reflash.

---

## Panel geometry

The game always draws into a `GFX_W x GFX_H` window; the driver places it in
the physical panel. The 135x240 ST7789 (T-Display) has its active area at
column 52, row 40 of the controller's 240x320 GRAM (portrait, MADCTL 0x00,
INVON for IPS panels — the driver handles both):

| Panel | PANEL_W/H | ST7789_COL/ROW_OFFSET | GFX_PANEL_X/Y |
|---|---|---|---|
| ST7789 135x240 (T-Display) | 135/240 | 52/40 | centred (3/56) |
| ST7789 240x240 (round tab) | 240/240 | 0/80 | 0/0 (or 56/56 centred) |
| ST7789 170x320 | 170/320 | 0/0 | centred |
| Full-panel game (240x240 game) | 240/240 | 0/80 | set GFX_W/H = 240/240 |

A game written for the CHGame 128x128 panel needs no geometry changes — the
window defaults are exactly that. Only change `GFX_W`/`GFX_H` if you want
the game itself to draw bigger (its layout code must agree).

---

## Touch buttons (the PCB shim)

The ESP32 has exactly ten touch-capable GPIOs:

```
T0=4  T1=0  T2=2  T3=15  T4=13  T5=12  T6=14  T7=27  T8=33  T9=32
```

(GPIO34-39 are input-only and **not** touch-capable.) A finger — or a copper
pad on the mount PCB — pulls the capacitance down and `touchRead(pin)` drops
below `CHGAME_TOUCH_THRESHOLD`. The table in `pins_esp32.h` maps each pin to
one CHGame button mask (`A_BUTTON`..`SELECT_BUTTON`, the framework's own
names); entries can be added, removed or re-pointed freely, and
`CHGAME_TOUCH_COUNT` must match the new entry count.

Default table: all ten except GPIO4 (the T-Display's backlight), with
GPIO32 as a spare second SELECT.

**Strapping-pin caveats for PCB traces:**

- **GPIO12** — a pull-up here at reset selects 1.8 V flash and the board
  won't boot. Never let the trace or any pull resist it high at reset.
- **GPIO0** — BOOT button, internal pull-up at reset; touch works, keep the
  trace short.
- **GPIO2** — boot-mode pull-down (floats); usually fine.
- **GPIO15** — MTDO, pulled down through the flash on many modules; fine for
  a high-impedance trace, keep away from VCC.

If the PCB reuses the T-Display's own pins, GPIO4 stays on the backlight.

`chgame_beforeExit()` (weak, ESP32-only) runs before the START-hold restart —
use it to flush a pending save.

---

## Host harness

`build/host/<Game>/harness` runs the game with a virtual clock and dumps its
framebuffer as PNGs (dependency-free stored-deflate writer):

```
--frames N        frames to simulate (default 600)
--dump-every N    dump every Nth flush (0 = every flush; default 30)
--out DIR         PNG output dir (must exist)
--txt             also print ASCII previews to stdout
```

- **Autopilot**: `build_host.sh` passes `-DARDURACER_REEL`, which enables the
  game's built-in `reelDirector()` (stage loads at frames 90/180/620/940/1260,
  AI driving after) — no button script needed. Games without one: remove the
  `-D` and script `chgame.injected` from game code or a host-side hook.
- **Scripted input**: `chgame.injected` is ORed into every `pollButtons()`
  snapshot, exactly like the debug protocol's injected input.
- **Clock**: `micros()`/`millis()` advance only while the game runs, so a
  30000-frame run takes about a second of wall time regardless of frame cost.
- **Saves**: `save::` keeps its two pages in RAM on the host — save/continue
  flows can be scripted by re-running the harness (pages don't persist
  between runs; add a file dump in `shim/Save.cpp`'s host branch if needed).

---

## How the shim works (differences from the real board)

- **Framebuffer**: `gfx_fb` is byte-for-byte the real CHGame one — 4 bpp,
  two pixels a byte, even x in the LOW nibble, `GFX_FB_STRIDE = GFX_W/2`.
  Direct `gfx_fb[...]` writers (tile blitters etc.) work unmodified.
- **Palette**: the 16-entry `gfx_pal[16]` RGB565 LUT is applied at flush
  time; the panel never sees more than 16 colours (all a game can address).
  `gfx_setPalette()`/fades behave as on the board.
- **Flush is synchronous**: `gfx_busy()` is always false, `gfx_wait()`
  returns at once, `gfx_flushAsync() == gfx_flush()`. Chunked callers use
  `gfx_chunkScratch()` (two 512 B buffers at 128 wide).
- **Audio**: the framework's effect sequencer (priority refusal, GLIDE/SOFT,
  Q8 semitone table, score + melody players) is intact, but stepped from
  `audio::update()` on a `millis()` accumulator (2 ms step quantum, capped at
  64 ms/tick) instead of the board's 1 kHz SysTick task. Output is direct
  LEDC on `CHGAME_PIN_BUZZER` (1/8 duty for SOFT notes) instead of the
  core's queued `tone()`. Silent under `CHGAME_HOST`.
- **Save**: the real record scheme (magic/version/seq/CRC-32 reflected,
  PAGE_A=0xF500 / PAGE_B=0xF600 by seq parity) persisted to NVS instead of
  the board's last-two-flash-pages. `store()` must run between `gfx_wait()`
  and the next flush, same as the board (the page is built in the chunk
  scratch).
- **Input**: the framework's snapshot/repeat/3-seconds-START semantics, read
  from the touch table instead of the button matrix. START-held exit is
  `esp_restart()` on the ESP32, `exit(0)` on the host.
- **RAMFUNC**: no SRAM-resident code section on the ESP32 — the macros expand
  to plain `noinline`. Games lose the ~3x flash-vs-SRAM speedup but behave
  identically.
- **Exit**: no bootloader menu on the ESP32 — START-hold restarts the game.

---

## Licensing

CHGfx is MIT, CHGame is Apache-2.0; the shim copies CHGfx sources verbatim —
see `THIRD_PARTY_NOTICES.md`.