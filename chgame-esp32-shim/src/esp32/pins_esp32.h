/// @file pins_esp32.h
/// @brief Every hardware knob of the ESP32 port, in one configurable place.
///
/// Defaults are the LilyGO TTGO T-Display (ESP32 + ST7789 135x240) with a
/// 128x128 game window centred in the panel. Override any of these with
/// -D build flags (arduino-cli: --build-property "compiler.cpp.extra_flags=...")
/// or edit the defaults here. PORTING.md lists which knobs each port type
/// usually needs to touch.
#pragma once

// ---------------------------------------------------------------------------
// Display wiring (TTGO T-Display defaults)
// ---------------------------------------------------------------------------
#ifndef CHGAME_PIN_TFT_MOSI
#define CHGAME_PIN_TFT_MOSI 19     // SPI MOSI -> panel SDI (GPIO19 is MISO on
                                   // generic VSPI; the T-Display wires SDI here)
#endif
#ifndef CHGAME_PIN_TFT_SCLK
#define CHGAME_PIN_TFT_SCLK 18     // SPI SCLK -> panel SCL
#endif
#ifndef CHGAME_PIN_TFT_CS
#define CHGAME_PIN_TFT_CS 5        // chip select
#endif
#ifndef CHGAME_PIN_TFT_DC
#define CHGAME_PIN_TFT_DC 16       // data/command
#endif
#ifndef CHGAME_PIN_TFT_RST
#define CHGAME_PIN_TFT_RST 23      // panel reset (-1 = tie to RESET/3V3)
#endif
#ifndef CHGAME_PIN_TFT_BL
#define CHGAME_PIN_TFT_BL 4        // backlight (PWM-capable on ESP32)
#endif
#ifndef CHGAME_TFT_BL_ON
#define CHGAME_TFT_BL_ON 1         // backlight active level
#endif
/// Display power enable: the TTGO T-Display needs GPIO14 driven HIGH before
/// the panel will work ("mandatory on TTGO T-Display" - same as nestickle's
/// display init). -1 disables it for boards that tie the rail permanently.
#ifndef CHGAME_PIN_TFT_PWR
#define CHGAME_PIN_TFT_PWR 14
#endif

// ---------------------------------------------------------------------------
// SPI clock. The real CHGfx runs the panel at 24 MHz (GFX_DIV2 from 48 MHz);
// the ST7789 takes up to ~62.5 MHz but wiring quality decides. gfx_setSpiDiv()
// maps GFX_DIV2..GFX_DIV16 onto divisors of this base clock.
// ---------------------------------------------------------------------------
#ifndef CHGAME_SPI_HZ
#define CHGAME_SPI_HZ 24000000UL
#endif

// ---------------------------------------------------------------------------
// Audio: one passive-buzzer GPIO driven by tone(). -1 disables audio.
// (The CHGame boards use PB10/PA1 piezo/magnetic buzzers; any GPIO works
// here - tone() bit-bangs or uses LEDC depending on the core.)
// ---------------------------------------------------------------------------
#ifndef CHGAME_PIN_BUZZER
#define CHGAME_PIN_BUZZER 25
#endif

// ---------------------------------------------------------------------------
// Buttons: one table, two kinds of entry.
//
//   touch (digital=0): capacitive. The ESP32 measures the pin's capacitance
//     with touchRead(); a finger (or the PCB's trace pad) pulls it DOWN.
//     The untouched level varies a lot with trace length and whatever the
//     PCB routes nearby, so every touch pin is calibrated at boot (32
//     samples averaged) and a press is a drop of at least
//     CHGAME_TOUCH_THRESHOLD_PERCENT% of that pin's own baseline - never a
//     fixed global threshold. Same scheme as nestickle/anotheresp32.
//
//   digital (digital=1): plain GPIO button, active LOW with a pull-up
//     (INPUT_PULLUP, or plain INPUT on GPIO34-39 which have no internal
//     pull-ups - those need an external one).
//
// The ESP32 has exactly ten touch-capable GPIOs:
//   T0=4  T1=0  T2=2  T3=15  T4=13  T5=12  T6=14  T7=27  T8=33  T9=32
// (GPIO34-39 are input-only and NOT touch-capable.)
//
// Default layout = nestickle's (the routed handheld PCB's wiring):
//   UP 15, DOWN 32, LEFT 2, RIGHT 13, A 27, B 33 (touch)
//   START 35 (top button, external pull-up), SELECT 0 (boot button)
// GPIO4 stays off the table (backlight) and GPIO14 is the display power
// enable (CHGAME_PIN_TFT_PWR), so neither is a button here.
//
// T-Display-only adjustment: GPIO33 has no trace on the bare board, so its
// touch baseline looks fine but a finger never pulls it - the B button is
// dead there. The default table therefore moves B onto GPIO0, the T-Display's
// BOOT button (digital, internal pull-up, active LOW), and drops SELECT
// (no other free pin; START's 3 s hold-to-exit is unaffected). Once the
// routed PCB's B trace exists, redefine CHGAME_TOUCH_BUTTONS with the
// nestickle table to get B on 33 and SELECT back on 0.
//
// Strapping-pin caveats for PCB traces:
//   GPIO0  BOOT button, internal pull-up at reset - fine as a button.
//   GPIO2  boot-mode pull-down (floats) - usually fine.
//   GPIO15 MTDO, pulled down through the flash on many modules - fine for
//          a high-impedance trace, keep it away from VCC.
//   GPIO12 flash-voltage strapping: a pull-up here at reset selects 1.8V
//          flash and the board won't boot. Do NOT let the trace or any
//          pull resist it high at reset.
// ---------------------------------------------------------------------------
#ifndef CHGAME_TOUCH_THRESHOLD_PERCENT
#define CHGAME_TOUCH_THRESHOLD_PERCENT 75   // press when reading < baseline*pct/100
#endif
#ifndef CHGAME_TOUCH_THRESHOLD_FLOOR
#define CHGAME_TOUCH_THRESHOLD_FLOOR 8      // ...but never a drop of less than this
#endif
/// Print the calibrated baselines at boot (nestickle does the same): the
/// quickest way to see a mis-wired trace on the serial monitor. 0 = silent.
#ifndef CHGAME_TOUCH_DEBUG
#define CHGAME_TOUCH_DEBUG 1
#endif

// The button masks the table's `button` column uses are the framework's
// (A_BUTTON..SELECT_BUTTON from the shim's shim/Input.h).
#include "../shim/Input.h"

struct TouchButton {
    uint8_t pin;        // GPIO number
    uint8_t button;     // CHGame button mask (A_BUTTON..SELECT_BUTTON)
    uint8_t digital;    // 1 = plain GPIO button (pull-up, active LOW)
                        // 0 = capacitive touch (boot-calibrated baseline)
};

#ifndef CHGAME_TOUCH_BUTTONS
#define CHGAME_TOUCH_BUTTONS \
    { 15, UP_BUTTON,     0 }, \
    { 32, DOWN_BUTTON,   0 }, \
    { 2,  LEFT_BUTTON,   0 }, \
    { 13, RIGHT_BUTTON,  0 }, \
    { 27, A_BUTTON,      0 }, \
    { 0,  B_BUTTON,      1 }, \
    { 35, START_BUTTON,  1 }
#endif

/// Number of entries in the table above. Ports that change CHGAME_TOUCH_BUTTONS
/// must redefine this too (the macro can't count its own entries).
#ifndef CHGAME_TOUCH_COUNT
#define CHGAME_TOUCH_COUNT 7
#endif