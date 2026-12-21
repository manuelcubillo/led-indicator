/**
 * @file charge_monitor.h
 * @brief Best-effort "is the battery charging?" and the charging LED pattern.
 *
 * The XIAO ESP32-C6 cannot read its charger (the charge LED is driven by the
 * charger IC alone), so charging is inferred from two sources:
 *
 *   - USB host: a PC is attached to the USB-C port (USB SOF packets seen).
 *     Immediate and reliable, but blind to wall chargers (no data lines).
 *   - Voltage trend, from the periodic battery readings:
 *       on  : a step up >= CHARGE_STEP_MV between two readings (charger
 *             plugged in) or a rise >= CHARGE_RISE_MV across the last
 *             CHARGE_WINDOW readings;
 *       off : the reading fell >= CHARGE_DROP_MV below the highest one of the
 *             window (charger unplugged: the charge current stops and the
 *             cell relaxes).
 *     Works with any charger but needs minutes, and may miss the flat part of
 *     the curve (3.8-3.9 V), where the voltage barely moves.
 *
 * A charging session lasts while either source says so. It is "full" once the
 * charger has held the cell at its final voltage long enough: the last
 * CHARGE_FULL_HOLD readings taken while charging were all >= CHARGE_FULL_MV -
 * CHARGE_FULL_TOL_MV (the current tapers off at constant voltage, which the
 * board cannot see, so time at that voltage stands in for it). While charging
 * and not full the pattern blinks at CHARGE_BLINK_MS; afterwards it is
 * released until the next session.
 */
#pragma once

#include <Arduino.h>
#include "battery_alerts.h"  // PatternState

class ChargeMonitor {
public:
    enum class Change : uint8_t { None, Started, Stopped };

    /** Feed one battery reading (every cfg::BATTERY_PERIOD_MS). */
    void addSample(uint16_t millivolts);

    /**
     * Poll the USB host state (debounced by cfg::USB_GONE_MS).
     * Returns whether charging started / stopped.
     */
    Change update(uint32_t nowMs);

    bool charging()   const { return _usb || _trend; }
    bool usbHost()    const { return _usb; }
    bool byTrend()    const { return _trend; }
    /** The current charging session reached "full" (see above). */
    bool fullReached() const { return _fullThisSession; }

    /** Charging LED pattern at nowMs (Released when not blinking). */
    PatternState pattern(uint32_t nowMs) const;
    /** Milliseconds until pattern() changes (UINT32_MAX when not blinking). */
    uint32_t msUntilPatternChange(uint32_t nowMs) const;

private:
    static constexpr size_t kMaxWindow = 32;

    bool blinking() const { return charging() && !_fullThisSession; }

    bool     _usb             = false;  // Debounced: seen within cfg::USB_GONE_MS.
    bool     _usbSeen         = false;
    uint32_t _usbSeenMs       = 0;
    bool     _trend           = false;
    bool     _fullThisSession = false;
    uint32_t _sinceMs         = 0;   // Start of the session (blink phase origin).
    uint16_t _window[kMaxWindow] = {};
    size_t   _count           = 0;   // Valid readings in _window (oldest first).
    uint8_t  _fullHold        = 0;   // Consecutive charging readings at the final voltage.
    bool     _wasCharging     = false;  // charging() as last reported by update().
};
