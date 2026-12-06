/// @file Audio.h
/// @brief CHGame shim: sound effects and music for the ESP32 port, the same
/// interface as the CHGame framework's chgame/Audio.h.
///
/// One passive buzzer on a GPIO plays one note at a time. Effects are the
/// framework's step lists with their priority rules (a new effect is refused
/// while one of higher priority sounds, and cuts off any other); music
/// (Playtune scores, hand-written melodies) plays under the effects.
///
/// The real board's sequencer runs in a 1 kHz SysTick interrupt; the shim
/// steps the same state machine from audio::update(), which the game calls
/// once per logic tick (60 Hz), keeping time off millis().
///
/// On the host harness (define CHGAME_HOST) it is silent: the same interface
/// with no hardware, remembering the last effect asked for (audio::simLast)
/// for scripts and tests - exactly like the framework's CHSIM build.
#pragma once
#include <stdint.h>

/// @brief Sound effects and music. Same namespace, macros and rules as the
/// CHGame framework's audio:::
/// @code
/// enum : uint8_t { SfxCursor, SfxWin, SFX_COUNT };
/// AUDIO_STEPS(SfxCursor) = { AUDIO_STEP(2100, 0, 10) };
/// AUDIO_STEPS(SfxWin)    = { AUDIO_STEP(2093, 0, 60), AUDIO_STEP(4186, 0, 170) };
/// const audio::Effect SOUNDS[] = { AUDIO_EFFECT(SfxCursor, 0), AUDIO_EFFECT(SfxWin, 3) };
/// audio::begin(SOUNDS, SFX_COUNT);   // in setup()
/// audio::sfx(SfxWin);                // any time
/// audio::update();                   // once per logic tick
/// @endcode
namespace audio {

/// @brief An effect step in three bytes. Write them with AUDIO_STEP() and AUDIO_REST().
/// @details 20 Hz is under half a percent of a piezo's 1-4 kHz: no ear hears
/// it, and the tables are half the size. A step lasts at most 510 ms.
struct Step {
    uint8_t hz,     ///< The pitch in 20 Hz units; 0 = a rest.
            endHz,  ///< The pitch it sweeps to, in 20 Hz units; 0 = none (holds hz).
            ms;     ///< The length in 2 ms units.
};
/// @brief An effect step: a pitch, the pitch it sweeps to, a length.
/// @param hz  Start pitch in Hz (rounded to 20 Hz).
/// @param end The pitch to sweep to in Hz, or 0 to hold hz.
/// @param ms  Length in milliseconds (rounded to 2 ms; at most 510).
#define AUDIO_STEP(hz, end, ms) \
    { (uint8_t)(((hz) + 10) / 20), (uint8_t)(((end) + 10) / 20), (uint8_t)(((ms) + 1) / 2) }
/// @brief A silent effect step.
/// @param ms Length in milliseconds (rounded to 2 ms; at most 510).
#define AUDIO_REST(ms) { 0, 0, (uint8_t)(((ms) + 1) / 2) }
/// @brief Declare an effect's step table, kept in flash.
/// @param name The table's name, for AUDIO_EFFECT().
#define AUDIO_STEPS(name) static const audio::Step name[]

/// @brief Flags ORed into an effect's priority (0-15).
enum : uint8_t {
    SOFT  = 0x10,       ///< A narrow pulse: quieter than everything else (clocks, ticks).
    GLIDE = 0x20,       ///< Sweeps change pitch at a cycle's end instead of restarting it.
};
/// @brief An effect: its steps, and its priority with flags. Write them with AUDIO_EFFECT().
struct Effect {
    const Step *steps;  ///< The step table (AUDIO_STEPS()).
    uint8_t n,          ///< Number of steps.
            flags;      ///< Priority 0-15, ORed with SOFT and GLIDE.
};
/// @brief An entry of the effects table.
/// @param steps A table declared with AUDIO_STEPS().
/// @param flags The priority (0-15), ORed with SOFT and GLIDE if wanted.
#define AUDIO_EFFECT(steps, flags) { steps, (uint8_t)(sizeof(steps) / sizeof((steps)[0])), (uint8_t)(flags) }

/// @brief Set up the buzzer with the game's effects.
/// @param effects The effects table, in the order of the game's enum (kept by pointer).
/// @param count   The number of effects.
/// @param on      Whether sound starts on (a saved option, for instance).
void begin(const Effect *effects, uint8_t count, bool on = true);
/// @brief Turn sound on or off (off: silent, effects refused, music stopped
/// in place - it carries on from there when sound comes back).
void setOn(bool on);
/// @brief Whether sound is on.
bool on();

/// @brief Play an effect. Refused while an effect of higher priority sounds;
/// cuts off any other.
/// @param id An index into the effects table, or the game's enum.
void sfx(uint8_t id);
/// @brief Play an effect raised in pitch: a combo that climbs.
/// @param id        An index into the effects table.
/// @param semitones How far to raise the whole effect, 0-12.
void sfx(uint8_t id, uint8_t semitones);
/// @brief Play an effect named by the game's enum.
template <class E> inline void sfx(E e) { sfx((uint8_t)e); }
/// @brief Play an effect named by the game's enum, raised in pitch.
template <class E> inline void sfx(E e, uint8_t semitones) { sfx((uint8_t)e, semitones); }
/// @brief One note made up on the spot (a typewriter, a click, a counter rolling).
/// @details It cuts off effects of priority 0 and 1, is refused over anything
/// higher, and is itself priority 0. To never play over any effect:
/// `if (!audio::playing()) audio::blip(...)`.
/// @param hz   Pitch in Hz.
/// @param ms   Length in milliseconds.
/// @param soft true for the quieter narrow pulse (as SOFT).
void blip(uint16_t hz, uint16_t ms, bool soft = false);
/// @brief One note at a priority, like an effect.
void note(uint16_t hz, uint16_t ms, uint8_t priority);
/// @brief Whether an effect is sounding (an effect, blip() or note()).
bool playing();

/// @brief How music is rendered on the one pin.
enum MusicMode : uint8_t {
    MUSIC_OFF,      ///< No music (held where it is).
    ARPEGGIO,       ///< A score's sounding voices take 6 ms turns (the default).
    LEAD            ///< The melody (channel 0) plays; the others fill only its real rests.
};
/// @brief Choose how music is rendered (default ARPEGGIO; MUSIC_OFF holds it).
void setMusic(uint8_t mode);
/// @brief Play a Playtune score under the effects (nullptr: stop).
void music(const uint8_t *score, bool loop = true);

/// @brief A melody: one line of notes, easy to write by hand.
/// @details (MIDI note, length) pairs: note 0 is a rest, a length counts
/// units of unitMs, and each note is let go gapMs early so repeated notes
/// stay apart. Middle C is 60; a piezo sings best from C6 (84) to C8 (108).
struct Melody {
    const uint8_t *notes;   ///< (MIDI note, length) pairs.
    uint8_t count,          ///< Number of pairs.
            unitMs,         ///< Milliseconds per length unit.
            gapMs;          ///< Silence at the end of each note, in milliseconds.
};
/// @brief Play a melody under the effects (it replaces any score).
void melody(const Melody &m, bool loop = true);
/// @brief Stop the music.
void stopMusic();
/// @brief Whether the music repeats (off: the score stops at its end).
void loopMusic(bool on);
/// @brief Whether music is playing (false once it has ended, and while sound
/// or music is off).
bool musicPlaying();

/// @brief Step the sequencer: once per logic tick (the game's loop).
void update();

/// @brief Status LED patterns. The ESP32 port has no status LED: accepted
/// and ignored (the host harness ignores them too).
enum Led : uint8_t {
    LED_OFF,
    LED_BLINK,
    LED_TRIPLE,
    LED_PARTY
};
/// @brief Start an LED pattern (no-op on this port).
void led(Led pattern);

/// @brief The last effect played (0xFF: none yet) - the framework's CHSIM
/// hook, kept so host tests can check what would have sounded.
extern uint8_t simLast;

}  // namespace audio