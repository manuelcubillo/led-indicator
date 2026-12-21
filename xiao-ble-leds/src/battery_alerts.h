/**
 * @file battery_alerts.h
 * @brief Battery state machine (low / charge complete) and the timing of the
 *        low-battery LED pattern. Pure logic: no hardware access.
 *
 *  - Low battery: entered when the charge drops below cfg::BATTERY_LOW_PCT and
 *    left at cfg::BATTERY_LOW_CLEAR_PCT (hysteresis).
 *  - Charge complete: the board cannot read the charger status, so "full"
 *    means the reading stayed >= cfg::BATTERY_FULL_DETECT_MV for
 *    cfg::BATTERY_FULL_SAMPLES consecutive measurements. It is reported every
 *    time the battery fills up, and re-armed once the charge drops below
 *    cfg::BATTERY_FULL_REARM_PCT (so a board left on USB reports it only once).
 *  - Pattern: while low, cfg::LOW_BAT_BLINKS flashes every
 *    cfg::LOW_BAT_REPEAT_MS. Between bursts the LED is released, so whatever
 *    it normally shows (e.g. the "dnd" signal) is visible again.
 */
#pragma once

#include <Arduino.h>

enum class BatteryEvent : uint8_t { None, LowEntered, LowCleared, Full };

/** What the low-battery pattern wants from its LED right now. */
enum class PatternState : uint8_t { Released, Lit, Dark };

class BatteryAlerts {
public:
    /** Feed one measurement. Returns at most one event. */
    BatteryEvent update(uint16_t millivolts, uint8_t percent);

    bool low() const { return _low; }

    /** State of the low-battery pattern at nowMs (Released when not low). */
    PatternState pattern(uint32_t nowMs) const;

    /** Milliseconds until pattern() changes (UINT32_MAX when not low). */
    uint32_t msUntilPatternChange(uint32_t nowMs) const;

private:
    bool     _low          = false;
    uint32_t _lowSinceMs   = 0;      // Start of the first burst.
    uint8_t  _fullSamples  = 0;      // Consecutive readings at or above FULL_DETECT_MV.
    bool     _fullReported = false;  // Waiting for the re-arm level.
};
