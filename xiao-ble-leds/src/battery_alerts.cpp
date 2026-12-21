/**
 * @file battery_alerts.cpp
 * @brief Low battery detection and low-battery pattern.
 */
#include "battery_alerts.h"
#include "config.h"

BatteryEvent BatteryAlerts::update(uint8_t percent) {
    BatteryEvent event = BatteryEvent::None;

    if (!_low && percent < cfg::BATTERY_LOW_PCT) {
        _low        = true;
        _lowSinceMs = millis();  // First burst starts right away.
        event       = BatteryEvent::LowEntered;
    } else if (_low && percent >= cfg::BATTERY_LOW_CLEAR_PCT) {
        _low  = false;
        event = BatteryEvent::LowCleared;
    }
    return event;
}

namespace {

constexpr uint32_t kStep  = cfg::LOW_BAT_BLINK_ON_MS + cfg::LOW_BAT_BLINK_OFF_MS;
constexpr uint32_t kBurst = kStep * cfg::LOW_BAT_BLINKS;
static_assert(kBurst <= cfg::LOW_BAT_REPEAT_MS, "low-battery burst longer than its period");

}  // namespace

PatternState BatteryAlerts::pattern(uint32_t nowMs) const {
    if (!_low) return PatternState::Released;

    const uint32_t phase = (nowMs - _lowSinceMs) % cfg::LOW_BAT_REPEAT_MS;
    if (phase >= kBurst) return PatternState::Released;
    return (phase % kStep) < cfg::LOW_BAT_BLINK_ON_MS ? PatternState::Lit : PatternState::Dark;
}

uint32_t BatteryAlerts::msUntilPatternChange(uint32_t nowMs) const {
    if (!_low) return UINT32_MAX;

    const uint32_t phase = (nowMs - _lowSinceMs) % cfg::LOW_BAT_REPEAT_MS;
    if (phase >= kBurst) return cfg::LOW_BAT_REPEAT_MS - phase;  // Next burst.
    const uint32_t inStep = phase % kStep;
    return inStep < cfg::LOW_BAT_BLINK_ON_MS ? cfg::LOW_BAT_BLINK_ON_MS - inStep  // Lit -> dark.
                                             : kStep - inStep;                    // Dark -> next.
}
