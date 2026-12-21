/**
 * @file power_button.cpp
 * @brief Debounce and short/long press detection for the power button.
 */
#include "power_button.h"
#include "config.h"
#include "event_log.h"
#include "power_manager.h"

#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>

namespace {

constexpr gpio_num_t kPin = static_cast<gpio_num_t>(cfg::PIN_POWER_BUTTON);

/**
 * Low level on the pin: the button is down. A level interrupt would fire
 * continuously while held, so it masks itself; armWake() unmasks it again
 * once the press is over.
 */
void onPressIsr(void*) {
    gpio_intr_disable(kPin);
    PowerManager::wakeLoopFromIsr();
}

}  // namespace

void PowerButton::begin() {
    // After a deep sleep wake-up the pin is still routed to the LP IO mux
    // (configured for EXT1); give it back to the digital GPIO matrix.
    rtc_gpio_deinit(static_cast<gpio_num_t>(cfg::PIN_POWER_BUTTON));
    pinMode(cfg::PIN_POWER_BUTTON, INPUT_PULLUP);

    const bool pressed = readPressed();
    _lastRaw       = pressed;
    _stablePressed = pressed;
    _ignoreCurrent = pressed;  // The wake-up press must not count.
    _longFired     = false;
    _rawChangedMs  = _pressedAtMs = millis();

    setupWake();
}

void PowerButton::setupWake() {
    // Non-IRAM ISR service: the handler may call flash functions. Another
    // module may have installed the service already, which is fine.
    const esp_err_t svc = gpio_install_isr_service(0);
    esp_err_t err = (svc == ESP_OK || svc == ESP_ERR_INVALID_STATE) ? ESP_OK : svc;
    if (err == ESP_OK) err = gpio_set_intr_type(kPin, GPIO_INTR_LOW_LEVEL);
    if (err == ESP_OK) err = gpio_isr_handler_add(kPin, onPressIsr, nullptr);
    // Light sleep: the same low level wakes the chip (the deep sleep wake-up
    // uses EXT1 instead, see deep_sleep.cpp).
    if (err == ESP_OK) err = gpio_wakeup_enable(kPin, GPIO_INTR_LOW_LEVEL);
    if (err == ESP_OK) err = esp_sleep_enable_gpio_wakeup();
    if (err != ESP_OK) {
        EventLog::add(EventSource::Sys, EventKind::Error, "button wake-up setup: %s",
                      esp_err_to_name(err));
    }
    gpio_intr_disable(kPin);  // armWake() enables it once the button is idle.
}

void PowerButton::armWake() {
    gpio_intr_enable(kPin);
}

ButtonEvent PowerButton::update() {
    const uint32_t now = millis();
    const bool raw = readPressed();

    if (raw != _lastRaw) {
        _lastRaw      = raw;
        _rawChangedMs = now;
    }

    // Accept a new state only once it has been stable for the debounce time.
    if (raw != _stablePressed && now - _rawChangedMs >= cfg::BUTTON_DEBOUNCE_MS) {
        _stablePressed = raw;
        if (raw) {
            _pressedAtMs = now;
            _longFired   = false;
        } else {
            const bool report = !_ignoreCurrent && !_longFired;
            _ignoreCurrent = false;
            if (report) return ButtonEvent::ShortPress;
        }
    }

    if (_stablePressed && !_ignoreCurrent && !_longFired &&
        now - _pressedAtMs >= cfg::BUTTON_LONG_PRESS_MS) {
        _longFired = true;
        return ButtonEvent::LongPress;
    }
    return ButtonEvent::None;
}

bool PowerButton::readPressed() const {
    return digitalRead(cfg::PIN_POWER_BUTTON) == LOW;  // Active low.
}
