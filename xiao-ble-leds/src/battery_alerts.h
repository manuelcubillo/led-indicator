/**
 * @file battery_alerts.h
 * @brief Low-battery state machine and the timing of the low-battery LED
 *        pattern. Pure logic: no hardware access. (Charging and charge
 *        complete are handled by ChargeMonitor.)
 *
 *  - Low battery: entered when the charge drops below cfg::BATTERY_LOW_PCT and
 *    left at cfg::BATTERY_LOW_CLEAR_PCT (hysteresis).
 *  - Pattern: while low, cfg::LOW_BAT_BLINKS flashes every
 *    cfg::LOW_BAT_REPEAT_MS. Between bursts the LED is released, so whatever
 *    it normally shows (e.g. the "dnd" signal) is visible again.
 */
#pragma once

#include <Arduino.h>

enum class BatteryEvent : uint8_t { None, LowEntered, LowCleared };

/** What the low-battery pattern wants from its LED right now. */
enum class PatternState : uint8_t { Released, Lit, Dark };

class BatteryAlerts {
public:
    /** Feed one measurement. Returns at most one event. */
    BatteryEvent update(uint8_t percent);

    bool low() const { return _low; }

    /** State of the low-battery pattern at nowMs (Released when not low). */
    PatternState pattern(uint32_t nowMs) const;

    /** Milliseconds until pattern() changes (UINT32_MAX when not low). */
    uint32_t msUntilPatternChange(uint32_t nowMs) const;

private:
    bool     _low          = false;
    uint32_t _lowSinceMs   = 0;      // Start of the first burst.
};
