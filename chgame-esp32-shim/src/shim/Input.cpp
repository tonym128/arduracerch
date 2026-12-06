/// @file Input.cpp
/// @brief CHGame shim: button snapshot, frame pacing, auto-repeat.
///
/// The hardware read differs per target:
///   - ESP32: the touch-pin table (esp32/pins_esp32.h), touchRead();
///   - host harness (define CHGAME_HOST): chgame.injected is the input.
/// Everything here is the framework's logic, so games behave identically.
#include <Arduino.h>
#include "Input.h"

CHGame chgame;

#ifdef CHGAME_HOST
#include <stdio.h>
#include <stdlib.h>

// The host harness drives buttons through chgame.injected, which pollButtons()
// ORs in exactly like the debug protocol's injected input.
uint8_t chgame_readButtons() { return 0; }

void chgame_exitToMenu() {
    fprintf(stderr, "chgame-shim: START held 3 s: exit to the menu\n");
    exit(0);
}

#else  // ESP32

#include <esp_system.h>
#include "../esp32/pins_esp32.h"

static const TouchButton TOUCH_TABLE[] = { CHGAME_TOUCH_BUTTONS };
static const uint8_t TOUCH_N = CHGAME_TOUCH_COUNT;

// Per-pin touch baselines, calibrated at boot (nestickle's scheme): the
// untouched touchRead() level varies wildly with trace length and PCB
// surroundings, so every touch pin gets its own threshold - a fixed global
// one either never fires or fires constantly.
static uint16_t s_baseline[CHGAME_TOUCH_COUNT];
static bool s_calibrated = false;

// Weak hook: if the sketch defines chgame_beforeExit(), it runs before the
// restart (e.g. to flush a pending save).
extern "C" void chgame_beforeExit(void) __attribute__((weak));

/// Average of SAMPLES readings 2 ms apart - the untouched capacitance level.
static uint16_t calibrateTouchPin(uint8_t pin) {
    uint32_t sum = 0;
    const int SAMPLES = 32;
    for (int i = 0; i < SAMPLES; i++) {
        sum += touchRead(pin);
        delay(2);
    }
    return (uint16_t)(sum / SAMPLES);
}

/// One-time button init, called from CHGame::boot(): calibrate every touch
/// pin's baseline and set the digital buttons' pull-up directions. Prints
/// the baselines so a mis-wired PCB is obvious on the serial monitor.
static void chgame_buttonsInit() {
    if (s_calibrated) return;
    for (uint8_t i = 0; i < TOUCH_N; i++) {
        if (TOUCH_TABLE[i].digital) {
            // Active LOW with a pull-up; GPIO34-39 have no internal pull-ups.
            pinMode(TOUCH_TABLE[i].pin,
                    TOUCH_TABLE[i].pin >= 34 ? INPUT : INPUT_PULLUP);
        } else {
            s_baseline[i] = calibrateTouchPin(TOUCH_TABLE[i].pin);
        }
    }
    s_calibrated = true;
#if CHGAME_TOUCH_DEBUG
    // The game never touches Serial; grab it at the monitor's usual baud
    // (nestickle's prints work the same way).
    Serial.begin(115200);
    delay(300);   // let the monitor attach before the first line
    Serial.printf("[touch] baselines:");
    for (uint8_t i = 0; i < TOUCH_N; i++) {
        if (TOUCH_TABLE[i].digital) Serial.printf(" btn%d", TOUCH_TABLE[i].pin);
        else Serial.printf(" p%d:%u", TOUCH_TABLE[i].pin, s_baseline[i]);
    }
    Serial.println();
#endif
}

/// Press threshold for one calibrated touch pin: a percentage of its own
/// baseline, but never a drop of less than the floor count (low-baseline
/// pins are noisy; require a real drop there).
static inline bool touchPinPressed(uint8_t i) {
    uint16_t baseline = s_baseline[i];
    if (baseline == 0) return false;
    uint16_t cur = touchRead(TOUCH_TABLE[i].pin);
    uint16_t threshold =
        (uint16_t)((uint32_t)baseline * CHGAME_TOUCH_THRESHOLD_PERCENT / 100);
    if (baseline > 12 && threshold > baseline - CHGAME_TOUCH_THRESHOLD_FLOOR)
        threshold = baseline - CHGAME_TOUCH_THRESHOLD_FLOOR;
    return cur < threshold;
}

uint8_t chgame_readButtons() {
    if (!s_calibrated) chgame_buttonsInit();
    uint8_t m = 0;
    for (uint8_t i = 0; i < TOUCH_N; i++) {
        bool down = TOUCH_TABLE[i].digital
                        ? (digitalRead(TOUCH_TABLE[i].pin) == LOW)
                        : touchPinPressed(i);
        if (down) m |= TOUCH_TABLE[i].button;
    }
    return m;
}

void chgame_exitToMenu() {
    // No menu on the ESP32: a plain reset starts the game again (the
    // framework's behaviour under a bootloader without the menu).
    if (chgame_beforeExit) chgame_beforeExit();
    esp_restart();
    for (;;) { }
}

#endif

void CHGame::boot() {
    cur = prev = chgame_readButtons();
}

void CHGame::setFrameRate(uint8_t fps) {
    period = 1000000u / fps;
    next = micros() + period;
}

bool CHGame::nextFrame() {
    if (lockstep >= 0) {
        if (lockstep == 0) return false;
        lockstep--;
        frameCount++;
        return true;
    }
    uint32_t now = micros();
    if ((int32_t)(now - next) < 0) return false;
    next += period;
    // Fell far behind (a save): resync instead of sprinting.
    if ((int32_t)(now - next) > (int32_t)(3 * period)) next = now + period;
    frameCount++;
    return true;
}

void CHGame::pollButtons() {
    prev = cur;
    cur = (uint8_t)(chgame_readButtons() | injected);
    for (uint8_t i = 0; i < 8; i++) {
        if (cur & (1u << i)) { if (held[i] < 0xFFFF) held[i]++; }
        else held[i] = 0;
    }
    if (startExits && held[6] >= 180) chgame_exitToMenu();     // START, 3 s of 60 Hz ticks
}

bool CHGame::repeat(uint8_t b, uint8_t delay, uint8_t rate) const {
    for (uint8_t i = 0; i < 8; i++) {
        if (!(b & (1u << i))) continue;
        uint16_t h = held[i];
        if (h == 1) return true;
        if (h > delay && ((h - delay) % rate) == 0) return true;
    }
    return false;
}