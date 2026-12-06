/// @file Input.h
/// @brief CHGame shim: the board's buttons and frame clock, API-identical to
/// the CHGame framework's chgame/Input.h.
///
/// The ESP32 has no CHGame board: the eight buttons come from the touch-pin
/// table in esp32/pins_esp32.h (touchRead), or from chgame.injected on the
/// host harness. Everything else - the masks, the snapshot semantics, the
/// auto-repeat, the 3 s START hold - is the framework's, copied so game code
/// written against the real Input.h compiles unchanged.
#pragma once
#include <stdint.h>

/// @brief The board's buttons. Same masks as the CHGame framework.
/// @{
#define A_BUTTON      (1u << 0)
#define B_BUTTON      (1u << 1)
#define UP_BUTTON     (1u << 2)
#define DOWN_BUTTON   (1u << 3)
#define LEFT_BUTTON   (1u << 4)
#define RIGHT_BUTTON  (1u << 5)
#define START_BUTTON  (1u << 6)
#define SELECT_BUTTON (1u << 7)

/// @brief Read the buttons straight from the hardware (the touch table, or
/// the harness's scripted state). Games normally use CHGame::pollButtons().
uint8_t chgame_readButtons();

/// @brief Leave for the menu. On the ESP32 there is no menu: this restarts
/// the game (a plain reset, like the framework's no-menu bootloader). On the
/// host harness it ends the run. Never returns.
[[noreturn]] void chgame_exitToMenu();

/// @brief The board's buttons and frame clock. There is one, @ref ::chgame.
class CHGame {
public:
    /// @brief Take a first reading (a button held at boot is not a press).
    void boot();
    /// @brief Set the frame rate nextFrame() paces to (default 60).
    void setFrameRate(uint8_t fps);
    /// @brief Whether it is time for the next frame (60.0 fps, resyncs when
    /// far behind). Free-running unless lockstep is set.
    bool nextFrame();

    /// @brief Take this frame's snapshot: reads the hardware, ORs in
    /// `injected`, updates the held counters, and exits after a 3 s START.
    void pollButtons();
    /// @brief The buttons held in this frame's snapshot.
    uint8_t buttons() const              { return cur; }
    /// @brief Whether all the buttons in a mask are held.
    bool pressed(uint8_t b) const        { return (cur & b) == b; }
    /// @brief Whether any of the buttons in a mask is held.
    bool anyPressed(uint8_t b) const     { return (cur & b) != 0; }
    /// @brief Whether a button went down this frame.
    bool justPressed(uint8_t b) const    { return (cur & ~prev & b) != 0; }
    /// @brief Whether a button was let go this frame.
    bool justReleased(uint8_t b) const   { return (prev & ~cur & b) != 0; }
    /// @brief Every button that went down this frame.
    uint8_t justPressedMask() const      { return (uint8_t)(cur & ~prev); }
    /// @brief Press edge, then auto-repeat while held (menus, bet adjust).
    bool repeat(uint8_t b, uint8_t delay = 18, uint8_t rate = 5) const;
    /// @brief Forget this frame's presses (a screen change should not also
    /// act on the new one).
    void clearButtonState()              { prev = cur; }

    /// @brief Whether frameCount is a multiple of n.
    bool everyXFrames(uint16_t n) const  { return (frameCount % n) == 0; }

    /// @brief Leave for the menu. Never returns.
    [[noreturn]] void exitToMenu()       { chgame_exitToMenu(); }

    uint32_t frameCount = 0;        ///< Frames since boot, counted by nextFrame().
    uint8_t  injected = 0;          ///< Buttons ORed into the physical ones.
    /// START held 3 s calls exitToMenu(); clear it in setup() if a game
    /// needs a long START hold.
    bool     startExits = true;
    /// Lockstep: < 0 free-running, else the frames nextFrame() may still run.
    int32_t  lockstep = -1;

private:
    uint8_t  cur = 0, prev = 0;
    uint16_t held[8] = {};          // frames each button has been held
    uint32_t period = 16667, next = 0;
};

/// @brief The one instance: chgame.boot(), chgame.pressed() ...
extern CHGame chgame;

/// @}