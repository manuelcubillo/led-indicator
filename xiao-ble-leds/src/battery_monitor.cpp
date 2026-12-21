/**
 * @file battery_monitor.cpp
 * @brief LiPo voltage measurement and state-of-charge estimation.
 */
#include "battery_monitor.h"
#include "config.h"

namespace {

/** One point of the discharge curve. */
struct CurvePoint {
    uint16_t mv;
    uint8_t  pct;
};

// Typical single-cell LiPo at low load, ordered from full to empty, written in
// real cell volts (full = 4200 mV). Good enough for a gauge; real capacity
// depends on the cell and its age.
constexpr uint16_t kNominalFullMv = 4200;

/** Nominal cell voltage -> what this board's ADC reads (cfg::BATTERY_FULL_MV at full). */
constexpr uint16_t reading(uint16_t nominalMv) {
    return static_cast<uint16_t>((static_cast<uint32_t>(nominalMv) * cfg::BATTERY_FULL_MV +
                                  kNominalFullMv / 2) / kNominalFullMv);
}

constexpr CurvePoint kCurve[] = {
    {reading(4200), 100}, {reading(4100), 90}, {reading(4000), 80}, {reading(3900), 65},
    {reading(3800), 50},  {reading(3750), 40}, {reading(3700), 30}, {reading(3650), 20},
    {reading(3600), 12},  {reading(3500), 5},  {reading(3300), 0},
};
static_assert(kCurve[0].mv == cfg::BATTERY_FULL_MV, "100 % must be the measured full reading");
constexpr size_t kCurveLen = sizeof(kCurve) / sizeof(kCurve[0]);

}  // namespace

void BatteryMonitor::begin() {
    // 11 dB attenuation gives the widest input range (~0..3.1 V on the C6),
    // which covers 4.2 V / 2 = 2.1 V with margin.
    // The first read attaches the pin to the ADC; attenuation can only be
    // set on a pin that is already configured as an analog channel.
    analogReadMilliVolts(cfg::PIN_BATTERY_ADC);
    analogSetPinAttenuation(cfg::PIN_BATTERY_ADC, ADC_11db);
    sample();
}

void BatteryMonitor::sample() {
    // analogReadMilliVolts() applies the factory eFuse calibration.
    uint32_t acc = 0;
    for (uint8_t i = 0; i < cfg::BATTERY_SAMPLES; ++i) {
        acc += analogReadMilliVolts(cfg::PIN_BATTERY_ADC);
    }
    const float pinMv = static_cast<float>(acc) / cfg::BATTERY_SAMPLES;

    _mv      = static_cast<uint16_t>(pinMv * cfg::BATTERY_DIVIDER + 0.5f);
    _percent = voltageToPercent(_mv);
}

uint8_t BatteryMonitor::voltageToPercent(uint16_t mv) {
    if (mv >= kCurve[0].mv)             return 100;
    if (mv <= kCurve[kCurveLen - 1].mv) return 0;

    // Find the segment that contains mv and interpolate linearly.
    for (size_t i = 1; i < kCurveLen; ++i) {
        if (mv >= kCurve[i].mv) {
            const CurvePoint& hi = kCurve[i - 1];
            const CurvePoint& lo = kCurve[i];
            return lo.pct + (uint32_t)(mv - lo.mv) * (hi.pct - lo.pct) / (hi.mv - lo.mv);
        }
    }
    return 0;
}
