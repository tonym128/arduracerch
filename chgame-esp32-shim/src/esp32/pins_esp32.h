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
// Touch buttons: the ESP32's touch-capable GPIOs, each mapped to one CHGame
// button. Touch reads with touchRead(pin) < CHGAME_TOUCH_THRESHOLD while a
// finger (or the PCB's trace pad) pulls the capacitance down. Pins not in
// the table are simply not read - add or remove entries freely; the table
// is the whole input layer.
//
// The ESP32 has exactly ten touch-capable GPIOs:
//   T0=4  T1=0  T2=2  T3=15  T4=13  T5=12  T6=14  T7=27  T8=33  T9=32
// (GPIO34-39 are input-only and NOT touch-capable.)
//
// Default: all ten except GPIO4, which is the T-Display's backlight.
// Strapping-pin caveats for the PCB traces:
//   GPIO0  BOOT button, internal pull-up at reset - touch works, keep the
//          trace short and don't fight the pull-up.
//   GPIO2  boot-mode pull-down (floats) - usually fine.
//   GPIO15 MTDO, pulled down through the flash on many modules - fine for
//          a high-impedance trace, keep it away from VCC.
//   GPIO12 flash-voltage strapping: a pull-up here at reset selects 1.8V
//          flash and the board won't boot. Do NOT let the trace or any
//          pull resist it high at reset.
// ---------------------------------------------------------------------------
#ifndef CHGAME_TOUCH_THRESHOLD
#define CHGAME_TOUCH_THRESHOLD 40
#endif

// The button masks the touch table's `button` column uses are the framework's
// (A_BUTTON..SELECT_BUTTON from the shim's shim/Input.h).
#include "../shim/Input.h"

struct TouchButton {
    uint8_t pin;        // GPIO number
    uint8_t button;     // CHGame button mask (A_BUTTON..SELECT_BUTTON)
};

#ifndef CHGAME_TOUCH_BUTTONS
#define CHGAME_TOUCH_BUTTONS \
    { 0,  A_BUTTON      }, \
    { 2,  B_BUTTON      }, \
    { 15, UP_BUTTON     }, \
    { 13, DOWN_BUTTON   }, \
    { 12, LEFT_BUTTON   }, \
    { 14, RIGHT_BUTTON  }, \
    { 27, START_BUTTON  }, \
    { 33, SELECT_BUTTON }, \
    { 32, SELECT_BUTTON }  /* spare pad: second SELECT; re-point to A etc. */
#endif

/// Number of entries in the table above. Ports that change CHGAME_TOUCH_BUTTONS
/// must redefine this too (the macro can't count its own entries).
#ifndef CHGAME_TOUCH_COUNT
#define CHGAME_TOUCH_COUNT 9
#endif