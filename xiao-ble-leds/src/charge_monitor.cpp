/**
 * @file charge_monitor.cpp
 * @brief Charging detection (USB host + voltage trend) and its LED pattern.
 */
#include "charge_monitor.h"
#include "config.h"

#include <driver/usb_serial_jtag.h>

static_assert(cfg::CHARGE_WINDOW >= 2, "the trend needs at least two readings");

void ChargeMonitor::addSample(uint16_t millivolts) {
    static_assert(cfg::CHARGE_WINDOW <= kMaxWindow, "CHARGE_WINDOW too large");
    const uint16_t prev = _count ? _window[_count - 1] : millivolts;

    // Append, dropping the oldest reading once the window is full.
    if (_count == cfg::CHARGE_WINDOW) {
        memmove(_window, _window + 1, (_count - 1) * sizeof(_window[0]));
        --_count;
    }
    _window[_count++] = millivolts;

    uint16_t highest = 0;
    for (size_t i = 0; i < _count; ++i) highest = max(highest, _window[i]);
    const uint16_t oldest = _window[0];

    if (!_trend) {
        const bool step = millivolts >= prev + cfg::CHARGE_STEP_MV;
        const bool rise = _count == cfg::CHARGE_WINDOW && millivolts >= oldest + cfg::CHARGE_RISE_MV;
        _trend = step || rise;
    } else if (highest >= millivolts + cfg::CHARGE_DROP_MV) {
        _trend = false;
        // Start a fresh window: the rise that led here must not re-trigger.
        _window[0] = millivolts;
        _count     = 1;
    }

    // End of charge: enough consecutive readings at the charger's final voltage.
    if (charging() && millivolts >= cfg::CHARGE_FULL_MV - cfg::CHARGE_FULL_TOL_MV) {
        if (_fullHold < UINT8_MAX) ++_fullHold;
    } else {
        _fullHold = 0;
    }
}

ChargeMonitor::Change ChargeMonitor::update(uint32_t nowMs) {
    if (usb_serial_jtag_is_connected()) {
        _usbSeen   = true;
        _usbSeenMs = nowMs;
    }
    _usb = _usbSeen && nowMs - _usbSeenMs < cfg::USB_GONE_MS;

    const bool is = charging();
    Change change = Change::None;
    if (is && !_wasCharging) {
        _sinceMs         = nowMs;
        _fullThisSession = false;
        _fullHold        = 0;
        change           = Change::Started;
    } else if (!is && _wasCharging) {
        _fullThisSession = false;
        _fullHold        = 0;
        change           = Change::Stopped;
    }
    _wasCharging = is;

    if (is && _fullHold >= cfg::CHARGE_FULL_HOLD) _fullThisSession = true;
    return change;
}

PatternState ChargeMonitor::pattern(uint32_t nowMs) const {
    if (!blinking()) return PatternState::Released;
    const uint32_t phase = (nowMs - _sinceMs) % cfg::CHARGE_BLINK_MS;
    return phase < cfg::CHARGE_BLINK_MS / 2 ? PatternState::Lit : PatternState::Dark;
}

uint32_t ChargeMonitor::msUntilPatternChange(uint32_t nowMs) const {
    if (!blinking()) return UINT32_MAX;
    constexpr uint32_t kHalf = cfg::CHARGE_BLINK_MS / 2;
    const uint32_t phase = (nowMs - _sinceMs) % cfg::CHARGE_BLINK_MS;
    return phase < kHalf ? kHalf - phase : cfg::CHARGE_BLINK_MS - phase;
}
