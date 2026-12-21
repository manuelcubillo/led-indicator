/**
 * @file battery_monitor.h
 * @brief Reads the LiPo voltage through an external divider and converts it
 *        to an approximate state of charge (0..100 %).
 */
#pragma once

#include <Arduino.h>

class BatteryMonitor {
public:
    void begin();

    /** Take a fresh averaged measurement and update the cached values. */
    void sample();

    uint16_t millivolts() const { return _mv; }
    uint8_t  percent()    const { return _percent; }

private:
    /** Piecewise-linear LiPo discharge curve (resting voltage). */
    static uint8_t voltageToPercent(uint16_t mv);

    uint16_t _mv      = 0;
    uint8_t  _percent = 0;
};
