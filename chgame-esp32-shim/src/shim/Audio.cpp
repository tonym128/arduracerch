/// @file Audio.cpp
/// @brief CHGame shim: the effect sequencer and music players, ported from
/// the CHGame framework's Audio.cpp with the hardware layer swapped.
///
/// The state machine is the framework's: effect steps with 20 Hz pitch
/// units and ms lengths, priority refusal (a new effect is refused while one
/// of higher priority sounds, and cuts off any other), GLIDE sweeps, Q8
/// semitone transposition, blip()/note() as one-step effects, and the
/// Playtune-score / melody music players that render under the effects.
///
/// The real board steps this in a 1 kHz SysTick interrupt; the shim steps it
/// from update() once per logic tick, keeping time off millis() (the game
/// calls update() every loop iteration, so the tick granularity is the loop
/// period - steps are 2 ms-quantised, which is the framework's own quantum).
///
/// Output: a passive buzzer on CHGAME_PIN_BUZZER via LEDC (synchronous, no
/// queue - the core's tone() task would backlog at 1 kHz). SOFT notes get a
/// 1/8 duty instead of 50%, the framework's "narrow pulse, quieter".
///
/// On the host harness (define CHGAME_HOST) it is silent, exactly like the
/// framework's CHSIM build: the same interface, remembering the last effect
/// in simLast for scripts and tests.
#include <Arduino.h>
#include "Audio.h"

namespace audio {

uint8_t simLast = 0xFF;

static const Effect *table = nullptr;

// --- Sequencer state (the framework's, minus the volatile/IRQ guards) --------
static const Step *fxSteps = nullptr;
static uint8_t fxN = 0, fxI = 0, fxPrio = 0;
static uint16_t fxPitch = 256;          // Q8: sfx()'s transposition
static uint16_t fxT = 0;
__attribute__((unused)) static Step oneStep;   // blip() and note()

static const uint8_t *score = nullptr;           // a Playtune score ...
static const Melody *mel = nullptr;             // ... or a melody
static const uint8_t *scorePos = nullptr;
static uint8_t melI = 0;
static uint16_t melT = 0;
static uint16_t scoreWait = 0;
static bool scoreLoops = true;          // honour the score's restart (0xE0)
static uint8_t notes[4];               // MIDI note per channel, 0 = off
static uint8_t arpT = 0, arpCh = 0, leadHold = 0;
static const uint8_t ARP_MS = 6;                // arpeggio: ms per note
// Lead: how long the melody must be silent before other voices fill in -
// just over the 12 ms gap tools/make_music.py leaves between notes.
static const uint8_t LEAD_HOLD_MS = 20;

static bool started = false, running = false;
static bool soft, glide;               // the effect's flags
static uint8_t musicMode = ARPEGGIO;
static uint16_t lastHz = 0;
static uint8_t ledPattern = 0;
static uint16_t ledT = 0;

// --- Hardware: the buzzer pin ------------------------------------------------
#ifdef CHGAME_HOST
// The simulator is silent (as the framework's CHSIM build).
static void hwInit() {}
static void tone(uint16_t, bool) {}
__attribute__((unused)) static void silence() { lastHz = 0; running = false; }
#else
#include "../esp32/pins_esp32.h"
#include <esp32-hal-ledc.h>

static bool ledcAttached = false;

static void silence();   // defined below; hwInit() needs it first

static void hwInit() {
    if (CHGAME_PIN_BUZZER < 0) return;
    if (!ledcAttached) {
        ledcAttach(CHGAME_PIN_BUZZER, 1000, 10);   // any start freq; WriteTone sets it
        ledcAttached = true;
    }
    lastHz = 1;
    silence();
}

// The framework restarts the timer on every pitch change (effects are voiced
// that way, unless they GLIDE). LEDC's WriteTone changes the frequency of a
// running channel in place, so "smooth" and "restart" collapse into one call;
// lastHz still skips no-ops.
static void tone(uint16_t hz, bool) {
    if (hz == lastHz) return;
    lastHz = hz;
    if (!hz) { silence(); return; }
    ledcWriteTone(CHGAME_PIN_BUZZER, hz);
    // SOFT: the narrow pulse (1/8 duty) instead of the usual half.
    ledcWrite(CHGAME_PIN_BUZZER, soft ? (1023u / 8) : (1023u / 2));
    running = true;
}

static void silence() {
    if (ledcAttached && lastHz) ledcWriteTone(CHGAME_PIN_BUZZER, 0);
    lastHz = 0;
    running = false;
}
#endif

// MIDI note -> Hz: the top octave (C8..B8), shifted down.
static uint16_t noteHz(uint8_t n) {
    static const uint16_t TOP[12] = {4186, 4435, 4699, 4978, 5274, 5588, 5920, 6272, 6645, 7040, 7459, 7902};
    int sh = 9 - n / 12;
    return sh >= 0 ? (uint16_t)(TOP[n % 12] >> sh) : 0;
}

static void scoreTick() {
    if (!scorePos) return;
    if (scoreWait) { scoreWait--; return; }
    for (int guard = 0; guard < 16; guard++) {
        uint8_t b = *scorePos;
        if (b < 0x80) {                          // wait, 2 bytes big-endian ms
            scoreWait = (uint16_t)((b << 8) | scorePos[1]);
            scorePos += 2;
            if (scoreWait) { scoreWait--; return; }
            continue;
        }
        uint8_t cmd = b & 0xF0, ch = b & 3;
        if (cmd == 0x90) { notes[ch] = scorePos[1]; scorePos += 2; }
        else if (cmd == 0x80) { notes[ch] = 0; scorePos += 1; }
        else if (b == 0xE0 && scoreLoops) { scorePos = score; }
        else { scorePos = nullptr; for (auto &n : notes) n = 0; return; }
    }
}

// A melody plays through channel 0, a note at a time.
static void melodyTick() {
    if (!scorePos) return;
    uint8_t note = mel->notes[melI * 2];
    uint16_t len = (uint16_t)(mel->notes[melI * 2 + 1] * mel->unitMs);
    notes[0] = note && melT + mel->gapMs < len ? note : 0;
    if (++melT >= len) {
        melT = 0;
        if (++melI >= mel->count) {
            melI = 0;
            if (!scoreLoops) { scorePos = nullptr; notes[0] = 0; }
        }
    }
}

// The music note to sound this millisecond.
static uint16_t musicHz() {
    if (musicMode == LEAD) {
        // Lead: the melody wins. Its short gaps between notes stay silent
        // (filling them with the bass for a few ms is what garbles a tune);
        // the other voices only take over when the melody really rests.
        if (notes[0]) { leadHold = LEAD_HOLD_MS; return noteHz(notes[0]); }
        if (leadHold) { leadHold--; return 0; }
        for (uint8_t k = 1; k < 4; k++) if (notes[k]) return noteHz(notes[k]);
        return 0;
    }
    // Arpeggio: every ARP_MS move on to the next channel that is sounding
    // (at once if the current one stops), so voices take even turns.
    if (++arpT >= ARP_MS || !notes[arpCh]) {
        arpT = 0;
        for (uint8_t k = 0; k < 4; k++) {
            arpCh = (arpCh + 1) & 3;
            if (notes[arpCh]) break;
        }
    }
    return notes[arpCh] ? noteHz(notes[arpCh]) : 0;
}

// The music players: they keep time every millisecond, and give the note to
// sound when no effect has the pin.
static uint16_t scorePlayer(bool sound)  { scoreTick();  return sound ? musicHz() : 0; }
static uint16_t melodyPlayer(bool sound) {      // one voice: no arpeggio or lead needed
    melodyTick();
    return sound && notes[0] ? noteHz(notes[0]) : 0;
}
static uint16_t (*player)(bool sound) = nullptr;

// One millisecond of the sequencer: the framework's osSystickHandler body.
static void tick1ms() {
    if (!started) return;
    const Step *s = fxSteps;
    uint16_t m = musicMode && player ? player(!s) : 0;
    if (s) {
        const Step &st = s[fxI];
        uint16_t hz = (uint16_t)(st.hz * 20), ms = (uint16_t)(st.ms * 2);
        bool sweep = hz && st.endHz;
        if (sweep) hz = (uint16_t)(hz + ((int32_t)st.endHz * 20 - hz) * fxT / ms);
        hz = (uint16_t)((uint32_t)hz * fxPitch >> 8);             // 256: as written
        bool smooth = glide && sweep && fxT;
        if (++fxT >= ms) {
            fxT = 0;
            if (++fxI >= fxN) { fxSteps = nullptr; fxPrio = 0; }
        }
        tone(hz, smooth);
    } else {
        soft = false;
        tone(m, true);
    }
}

// --- Public API ----------------------------------------------------------------

void begin(const Effect *effects, uint8_t count, bool on) {
    table = effects; (void)count;               // (the count documents the table)
    setOn(on);
}

void setOn(bool o) {
    if (!o || !table) {
        started = false;
        lastHz = 1; tone(0, false);
        return;
    }
    if (!started) hwInit();
    started = true;
}

bool on() { return started; }

#ifndef CHGAME_HOST
// The effect engine (priority, steps, sweeps) only runs on the board; the
// host build is silent and just remembers simLast.
// An effect already sounding above priority `prio` keeps the pin.
static bool busy(uint8_t prio) { return !started || (fxSteps && prio < fxPrio); }

static void start(const Step *st, uint8_t n, uint8_t flags, uint16_t pitch) {
    fxSteps = st; fxN = n; fxI = 0; fxT = 0; fxPrio = flags & 15; fxPitch = pitch;
    soft = (flags & SOFT) != 0; glide = (flags & GLIDE) != 0;
    lastHz = 1;                              // restart the tone with the new duty
}

static void play(uint8_t id, uint16_t pitch) {
    if (!started) return;                    // (started means begin() gave the table)
    const Effect &e = table[id];
    if (!busy(e.flags & 15)) start(e.steps, e.n, e.flags, pitch);
}
#endif

void sfx(uint8_t id) {
#ifdef CHGAME_HOST
    if (started) simLast = id;
#else
    play(id, 256);
#endif
}

void sfx(uint8_t id, uint8_t n) {
#ifdef CHGAME_HOST
    (void)n;
    sfx(id);
#else
    static const uint16_t SEMI[13] = {256, 271, 287, 304, 323, 342, 362, 384, 406, 431, 456, 483, 512};
    play(id, SEMI[n > 12 ? 12 : n]);
#endif
}

// One step made up on the spot; it may cut off effects up to priority `over`.
static void one(uint16_t hz, uint16_t ms, uint8_t flags, uint8_t over) {
#ifdef CHGAME_HOST
    (void)hz; (void)ms; (void)flags; (void)over;
#else
    if (busy(over)) return;
    oneStep.hz = (uint8_t)((hz + 10) / 20); oneStep.endHz = 0; oneStep.ms = (uint8_t)((ms + 1) / 2);
    start(&oneStep, 1, flags, 256);
#endif
}

void blip(uint16_t hz, uint16_t ms, bool s) { one(hz, ms, s ? SOFT : 0, 1); }

void note(uint16_t hz, uint16_t ms, uint8_t priority) { one(hz, ms, priority & 15, priority & 15); }

bool playing() { return fxSteps != nullptr; }

void setMusic(uint8_t mode) {
    musicMode = mode;
    if (!mode) for (auto &x : notes) x = 0;
}

void music(const uint8_t *s, bool loop) {
    score = s; mel = nullptr; scorePos = s; scoreWait = 0; scoreLoops = loop;
    for (auto &x : notes) x = 0;
    leadHold = 0;
    player = scorePlayer;
}

void melody(const Melody &m, bool loop) {
    score = nullptr; mel = &m; scorePos = m.notes; melI = 0; melT = 0; scoreLoops = loop;
    for (auto &x : notes) x = 0;
    leadHold = 0;
    player = melodyPlayer;
}

void loopMusic(bool o) { scoreLoops = o; }

// With sound or music off the score is not advanced, so it counts as finished.
bool musicPlaying() { return started && musicMode && scorePos; }

void stopMusic() {
    scorePos = nullptr;
    for (auto &x : notes) x = 0;
}

void led(Led p) { (void)p; ledPattern = 0; ledT = 0; }   // no LED on this port

void update() {
    // Step the sequencer once per elapsed millisecond (the framework's 1 kHz
    // tick), capped so a long stall resyncs instead of sprinting to catch up.
    static uint32_t lastMs = 0;
    uint32_t now = millis();
    uint32_t elapsed = now - lastMs;
    lastMs = now;
    if (elapsed > 64) elapsed = 64;
    for (uint32_t i = 0; i < elapsed; i++) tick1ms();

    // The LED patterns (no LED on this port: the timing state just runs).
    if (!ledPattern) return;
    ledT++;
    switch (ledPattern) {
        case LED_BLINK:  if (ledT > 12) ledPattern = 0; break;
        case LED_TRIPLE: if (ledT > 48) ledPattern = 0; break;
        case LED_PARTY:  if (ledT > 240) ledPattern = 0; break;
    }
}

}  // namespace audio