/// @file CHGame.h
/// @brief The one include for a CHGame sketch on the ESP32 port shim.
///
/// The game's `#include <CHGame.h>` resolves here when this directory is on
/// the include path ahead of the CHGame framework package (the ESP32 build
/// never installs the framework, so there is no clash; the host harness uses
/// the same header). It brings, on top of the shim's CHGfx.h:
///
/// | Header | What it gives |
/// |---|---|
/// | shim/Input.h  | CHGame `chgame`: buttons (touch table or injected), frame pacing, auto-repeat |
/// | shim/Audio.h  | audio::: effect steps with the framework's priority rules, music, blip() |
/// | shim/Save.h   | save::: a CRC'd record in two pages (NVS on the ESP32, RAM on the host) |
///
/// and the RAMFUNC macros (off-target: plain noinline - there is no SRAM-resident
/// code section on the ESP32). Games that call pal::, fmt::, dbg::, fonts,
/// textFx or sprite4 need those framework headers ported too; see PORTING.md.
#pragma once

#include <Arduino.h>

// CHGfx: framebuffer geometry, panel placement and the drawing API.
#include "CHGfx.h"

// RAMFUNC: the framework puts hot loops in SRAM; off-target they are just
// noinline (the ESP32 runs from flash with a cache, like the host).
#define CHGAME_RAMFUNC(name) __attribute__((noinline))
#define CHGAME_APP_RAMFUNC(name) __attribute__((noinline))
#ifndef RAMFUNC
#define RAMFUNC(name) CHGAME_APP_RAMFUNC(name)
#endif

// Buttons and frame clock.
#include "shim/Input.h"

// Sound effects and music.
#include "shim/Audio.h"

// Saving.
#include "shim/Save.h"