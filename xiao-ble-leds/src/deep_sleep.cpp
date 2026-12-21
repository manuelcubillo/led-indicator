/**
 * @file deep_sleep.cpp
 * @brief Wake-up source configuration and deep sleep entry.
 */
#include "deep_sleep.h"
#include "config.h"

#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>

namespace {

gpio_num_t buttonGpio() {
    return static_cast<gpio_num_t>(cfg::PIN_POWER_BUTTON);
}

/** ESP-IDF 6 replaced esp_sleep_get_wakeup_cause() with a bitmap API. */
bool wokeBy(esp_sleep_source_t source) {
    return (esp_sleep_get_wakeup_causes() & BIT(source)) != 0;
}

/**
 * Undo the light-sleep wake-up of PowerButton (GPIO level interrupt): deep
 * sleep is woken through EXT1 on the LP IO instead.
 */
void disableLightSleepWakeup() {
    gpio_intr_disable(buttonGpio());
    gpio_isr_handler_remove(buttonGpio());
    gpio_wakeup_disable(buttonGpio());
    gpio_set_intr_type(buttonGpio(), GPIO_INTR_DISABLE);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
}

/**
 * Block until the button has been released for a full debounce interval.
 * The pin may still be routed to the LP IO mux (e.g. right after a wake-up),
 * so it is handed back to the digital GPIO matrix first.
 */
void waitForButtonRelease() {
    rtc_gpio_deinit(buttonGpio());
    pinMode(cfg::PIN_POWER_BUTTON, INPUT_PULLUP);

    uint32_t releasedSince = millis();
    while (millis() - releasedSince < cfg::BUTTON_DEBOUNCE_MS) {
        if (digitalRead(cfg::PIN_POWER_BUTTON) == LOW) releasedSince = millis();
        delay(5);
    }
}

/** EXT1 wake-up on LOW, with the LP pull-up kept powered during sleep. */
void armButtonWakeup() {
    const gpio_num_t pin = buttonGpio();

    // Keep the RTC/LP peripherals powered so the LP pull-up stays active.
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);

    rtc_gpio_init(pin);
    rtc_gpio_set_direction(pin, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pulldown_dis(pin);
    rtc_gpio_pullup_en(pin);

    const esp_err_t err = esp_sleep_enable_ext1_wakeup_io(1ULL << pin, ESP_EXT1_WAKEUP_ANY_LOW);
    if (err != ESP_OK) {
        LOG("[sleep] EXT1 wake-up setup failed: %s\n", esp_err_to_name(err));
    }
}

}  // namespace

bool DeepSleep::wokeByButton() {
    return wokeBy(ESP_SLEEP_WAKEUP_EXT1);
}

bool DeepSleep::wokeByTimer() {
    return wokeBy(ESP_SLEEP_WAKEUP_TIMER);
}

void DeepSleep::enter(uint32_t timerSec) {
    disableLightSleepWakeup();
    waitForButtonRelease();
    armButtonWakeup();

    if (timerSec > 0) {
        esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(timerSec) * 1000000ULL);
        LOG("[sleep] Deep sleep for %lu s (or until the button is pressed)\n",
            static_cast<unsigned long>(timerSec));
    } else {
        LOG("[sleep] Deep sleep until the button is pressed\n");
    }
#if APP_DEBUG_LOG
    Serial.flush();
#endif
    esp_deep_sleep_start();
    // esp_deep_sleep_start() never returns; this silences the compiler.
    while (true) {}
}
