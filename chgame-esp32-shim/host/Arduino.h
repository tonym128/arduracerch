/// @file Arduino.h
/// @brief Host-harness stand-in for the Arduino core, so CHGame game code
/// (and the shim) compiles unchanged off-target.
///
/// The game only ever calls micros() (its frame clock) and, through the
/// shim, millis() (the audio sequencer); everything else here exists for
/// API parity or for the shim's non-host branches. The virtual clock is
/// advanced by the harness (host_clock_set_us() / host_clock_advance_us()).
#pragma once
#include <stdint.h>
#include <stddef.h>

/// @brief Virtual clock: microseconds since boot. Advanced by the harness,
///        not by wall time, so a run is bit-for-bit reproducible.
uint32_t micros();
/// @brief Virtual clock in milliseconds (micros() / 1000).
uint32_t millis();
/// @brief Advance the virtual clock (the harness drives the frame pacing).
/// @param us Microseconds to add.
void host_clock_advance_us(uint32_t us);

/// @brief Busy-wait stand-in: just advances the virtual clock.
/// @param ms Milliseconds.
void delay(uint32_t ms);
/// @brief Busy-wait stand-in: advances the virtual clock.
/// @param us Microseconds.
void delayMicroseconds(uint32_t us);

/// @brief Arduino's map(), for parity (the games use their own scaling).
/// @return The input scaled from [in_min, in_max] onto [out_min, out_max].
long map(long x, long in_min, long in_max, long out_min, long out_max);

/// @brief Buzzer stand-in (the shim's host branch is silent anyway).
/// @param pin GPIO the tone would sound on (ignored).
/// @param freq Frequency in Hz (ignored).
/// @param duration Milliseconds, 0 = until noTone() (ignored).
void tone(uint8_t pin, uint16_t freq, uint32_t duration = 0);
/// @brief Buzzer stand-in.
/// @param pin GPIO (ignored).
void noTone(uint8_t pin);

/// @brief Touch-button stand-in: never touched on the host (the shim's
///        host branch reads chgame.injected instead).
/// @param pin GPIO (ignored).
/// @return A value above CHGAME_TOUCH_THRESHOLD (not touched).
uint16_t touchRead(uint8_t pin);

/// @brief LED stand-in (the ESP32 port has no status LED).
/// @param pin GPIO (ignored).
/// @param value Level (ignored).
void pinMode(uint8_t pin, uint8_t value);
/// @brief LED stand-in.
/// @param pin GPIO (ignored).
/// @param value Level (ignored).
void digitalWrite(uint8_t pin, uint8_t value);