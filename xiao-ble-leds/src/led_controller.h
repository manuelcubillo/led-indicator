/**
 * @file led_controller.h
 * @brief Non-blocking driver for N independent PWM LEDs.
 *
 * Each LED has three properties that can be changed independently:
 *   - mode:       OFF, ON (steady) or BLINK
 *   - brightness: 0..100 %
 *   - blink period (full on+off cycle, ms)
 *
 * update() drives the blink timing without delay(), so BLE and the rest of the
 * firmware keep running. It does not need to be called continuously:
 * msUntilNextChange() says when the next blink edge is due, so loop() can
 * block (and the chip light-sleep) until then. The PWM itself runs in
 * hardware and keeps running during light sleep, so a steady LED costs no
 * wake-ups at all.
 *
 * An LED can also be temporarily overridden (forced lit at 100 % or dark) by
 * a system indication such as the low-battery pattern. The override only
 * changes the output: the LED's state (mode, brightness, period) is kept and
 * reported as usual, and is shown again once the override is cleared.
 */
#pragma once

#include <Arduino.h>

/** Logical LED identifiers. The numeric value is the index in the array. */
enum class LedId : uint8_t { Red = 0, Yellow = 1, Blue = 2, Count = 3 };

/** Operating mode of a single LED. */
enum class LedMode : uint8_t { Off, On, Blink };

/** Snapshot of one LED's state (used for status reports). */
struct LedState {
    LedMode  mode         = LedMode::Off;
    uint8_t  brightness   = 100;   // Percent, 0..100.
    uint32_t blinkPeriod  = 1000;  // Full cycle in ms.
};

class LedController {
public:
    /** Attach PWM to all LED pins and switch everything off. */
    void begin();

    /** Drive blink timing. Call from loop(), at the latest when msUntilNextChange() is due. */
    void update();

    /**
     * Milliseconds until update() has a blink edge to apply (0 = already due).
     * UINT32_MAX when no LED is blinking.
     */
    uint32_t msUntilNextChange(uint32_t nowMs) const;

    void setMode(LedId id, LedMode mode);
    void setBrightness(LedId id, uint8_t percent);
    /** Starts blinking with the given full-cycle period (clamped to limits). */
    void setBlink(LedId id, uint32_t periodMs);

    /** Force an LED lit (100 %) or dark, regardless of its state. */
    void setOverride(LedId id, bool lit);
    /** Return the LED to its normal state. */
    void clearOverride(LedId id);

    /** Turn every LED off, clear overrides and release the outputs (before deep sleep). */
    void allOff();

    /**
     * Blocking visual confirmation: light every LED at full brightness for
     * durationMs, then restore each LED to its previous state.
     */
    void flashAll(uint32_t durationMs);

    const LedState& state(LedId id) const { return _leds[idx(id)].state; }

    /** Human readable name ("red", "yellow", "blue"). */
    static const char* name(LedId id);

private:
    struct Channel {
        uint8_t  pin;
        uint8_t  channel;               // LEDC channel number.
        LedState state;
        bool     blinkPhaseOn = false;  // Current half-cycle while blinking.
        uint32_t lastToggleMs = 0;
        bool     overridden   = false;  // System indication owns the output.
        bool     overrideLit  = false;
    };

    static constexpr size_t kCount = static_cast<size_t>(LedId::Count);
    static size_t idx(LedId id) { return static_cast<size_t>(id); }

    /** Push the duty cycle that matches the channel state to the pin. */
    void apply(Channel& ch);
    /** Set a raw duty value on a channel. */
    static void write(const Channel& ch, uint32_t duty);
    /** Convert 0..100 % to a gamma-corrected LEDC duty value. */
    static uint32_t percentToDuty(uint8_t percent);

    Channel _leds[kCount];
};
