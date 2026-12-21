/**
 * @file power_button.h
 * @brief Debounced push button (to GND, internal pull-up) that reports
 *        short and long presses.
 *
 * Polled from loop(): update() never blocks. Between presses loop() does not
 * need to poll: armWake() enables a low-level interrupt that wakes the chip
 * from light sleep and unblocks loop() as soon as the button is pressed. The
 * interrupt disables itself on the first trigger; while busy() the button is
 * polled every cfg::BUTTON_POLL_MS and re-armed once it is idle again.
 *  - LongPress fires as soon as the button has been held for
 *    cfg::BUTTON_LONG_PRESS_MS (the user gets feedback without releasing).
 *  - ShortPress fires on release, only if no LongPress fired for that press.
 *  - A press already in progress when begin() runs (typically the one that
 *    woke the board from deep sleep) is ignored entirely: it produces neither
 *    a ShortPress on release nor a LongPress if held.
 */
#pragma once

#include <Arduino.h>

enum class ButtonEvent : uint8_t { None, ShortPress, LongPress };

class PowerButton {
public:
    /** Configure the pin and capture the press that may be in progress. */
    void begin();

    /** Sample the pin, debounce it and return at most one event. */
    ButtonEvent update();

    /** Debounced state: true while the button is held down. */
    bool isPressed() const { return _stablePressed; }

    /** True while pressed or bouncing: update() must keep being polled. */
    bool busy() const { return _stablePressed || _lastRaw != _stablePressed; }

    /** (Re)enable the press interrupt / light-sleep wake-up. Call when !busy(). */
    void armWake();

private:
    bool readPressed() const;
    void setupWake();

    bool     _lastRaw       = false;  // Last raw sample (pressed = true).
    bool     _stablePressed = false;  // Debounced state.
    bool     _ignoreCurrent = false;  // Press held since boot: swallow it.
    bool     _longFired     = false;  // LongPress already reported for this press.
    uint32_t _rawChangedMs  = 0;
    uint32_t _pressedAtMs   = 0;
};
