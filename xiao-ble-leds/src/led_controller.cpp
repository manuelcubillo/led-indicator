/**
 * @file led_controller.cpp
 * @brief Implementation of the non-blocking PWM LED driver.
 */
#include "led_controller.h"
#include "config.h"
#include "event_log.h"

#include <driver/ledc.h>

namespace {

constexpr ledc_mode_t  kSpeedMode = LEDC_LOW_SPEED_MODE;
constexpr ledc_timer_t kTimer     = LEDC_TIMER_0;

}  // namespace

void LedController::begin() {
    const uint8_t pins[kCount] = { cfg::PIN_LED_RED, cfg::PIN_LED_YELLOW, cfg::PIN_LED_BLUE };

    // ESP-IDF driver instead of the Arduino ledc* wrapper: only it exposes the
    // clock source and the light-sleep behaviour. RC_FAST is the clock that
    // can stay on in light sleep; KEEP_ALIVE keeps it on and the outputs
    // running, so the LEDs do not go dark while the chip sleeps.
    ledc_timer_config_t timer = {};
    timer.speed_mode      = kSpeedMode;
    timer.duty_resolution = static_cast<ledc_timer_bit_t>(cfg::PWM_RES_BITS);
    timer.timer_num       = kTimer;
    timer.freq_hz         = cfg::PWM_FREQ_HZ;
    timer.clk_cfg         = LEDC_USE_RC_FAST_CLK;
    esp_err_t err = ledc_timer_config(&timer);
    if (err != ESP_OK) {
        EventLog::add(EventSource::Sys, EventKind::Error, "LEDC timer: %s", esp_err_to_name(err));
    }

    for (size_t i = 0; i < kCount; ++i) {
        Channel& ch = _leds[i];
        ch.pin     = pins[i];
        ch.channel = static_cast<uint8_t>(i);

        ledc_channel_config_t c = {};
        c.gpio_num   = ch.pin;
        c.speed_mode = kSpeedMode;
        c.channel    = static_cast<ledc_channel_t>(ch.channel);
        c.timer_sel  = kTimer;
        c.duty       = 0;
        c.hpoint     = 0;
        c.sleep_mode = LEDC_SLEEP_MODE_KEEP_ALIVE;
        err = ledc_channel_config(&c);
        if (err != ESP_OK) {
            EventLog::add(EventSource::Sys, EventKind::Error, "LEDC channel %u (GPIO%u): %s",
                          ch.channel, ch.pin, esp_err_to_name(err));
        }
        apply(ch);
    }
}

void LedController::update() {
    const uint32_t now = millis();

    for (auto& ch : _leds) {
        if (ch.state.mode != LedMode::Blink) continue;

        // Each half of the period is one phase (on or off).
        const uint32_t halfPeriod = ch.state.blinkPeriod / 2;
        const uint32_t elapsed    = now - ch.lastToggleMs;
        if (elapsed < halfPeriod) continue;

        // Advance on the ideal grid, so the small wake-up latency does not
        // accumulate into a slower blink. After a long stall (e.g. a blocking
        // HTTPS request) restart the grid from now instead of catching up.
        ch.lastToggleMs = elapsed < 2 * halfPeriod ? ch.lastToggleMs + halfPeriod : now;
        ch.blinkPhaseOn = !ch.blinkPhaseOn;
        apply(ch);
    }
}

uint32_t LedController::msUntilNextChange(uint32_t nowMs) const {
    uint32_t next = UINT32_MAX;
    for (const auto& ch : _leds) {
        if (ch.state.mode != LedMode::Blink) continue;
        const uint32_t halfPeriod = ch.state.blinkPeriod / 2;
        const uint32_t elapsed    = nowMs - ch.lastToggleMs;
        next = min(next, elapsed >= halfPeriod ? 0 : halfPeriod - elapsed);
    }
    return next;
}

void LedController::setMode(LedId id, LedMode mode) {
    Channel& ch = _leds[idx(id)];
    ch.state.mode = mode;
    // Restart the blink cycle so it always begins with the "on" phase.
    ch.blinkPhaseOn = true;
    ch.lastToggleMs = millis();
    apply(ch);
}

void LedController::setBrightness(LedId id, uint8_t percent) {
    Channel& ch = _leds[idx(id)];
    ch.state.brightness = min<uint8_t>(percent, 100);
    apply(ch);
}

void LedController::setBlink(LedId id, uint32_t periodMs) {
    Channel& ch = _leds[idx(id)];
    ch.state.blinkPeriod = constrain(periodMs, cfg::BLINK_MIN_MS, cfg::BLINK_MAX_MS);
    setMode(id, LedMode::Blink);
}

void LedController::setOverride(LedId id, bool lit) {
    Channel& ch = _leds[idx(id)];
    if (ch.overridden && ch.overrideLit == lit) return;  // Avoid rewriting the duty.
    ch.overridden  = true;
    ch.overrideLit = lit;
    apply(ch);
}

void LedController::clearOverride(LedId id) {
    Channel& ch = _leds[idx(id)];
    if (!ch.overridden) return;
    ch.overridden = false;
    apply(ch);
}

void LedController::allOff() {
    for (auto& ch : _leds) {
        ch.overridden = false;
        ch.state.mode = LedMode::Off;
        apply(ch);
    }
}

void LedController::flashAll(uint32_t durationMs) {
    for (auto& ch : _leds) write(ch, percentToDuty(100));
    delay(durationMs);
    for (auto& ch : _leds) apply(ch);
}

const char* LedController::name(LedId id) {
    switch (id) {
        case LedId::Red:    return "red";
        case LedId::Yellow: return "yellow";
        case LedId::Blue:   return "blue";
        default:            return "?";
    }
}

void LedController::apply(Channel& ch) {
    if (ch.overridden) {
        write(ch, ch.overrideLit ? percentToDuty(100) : 0);
        return;
    }
    bool lit = false;
    switch (ch.state.mode) {
        case LedMode::Off:   lit = false;           break;
        case LedMode::On:    lit = true;            break;
        case LedMode::Blink: lit = ch.blinkPhaseOn; break;
    }
    write(ch, lit ? percentToDuty(ch.state.brightness) : 0);
}

void LedController::write(const Channel& ch, uint32_t duty) {
    const auto channel = static_cast<ledc_channel_t>(ch.channel);
    ledc_set_duty(kSpeedMode, channel, duty);
    ledc_update_duty(kSpeedMode, channel);
}

uint32_t LedController::percentToDuty(uint8_t percent) {
    // The eye perceives brightness roughly logarithmically; a square-law
    // (gamma 2) curve makes the 0..100 % slider feel linear.
    const uint32_t maxDuty = (1u << cfg::PWM_RES_BITS) - 1;
    const uint32_t p = min<uint8_t>(percent, 100);
    return (p * p * maxDuty) / (100u * 100u);
}
