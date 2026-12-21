/**
 * @file deep_sleep.h
 * @brief Single entry point to deep sleep and wake-up cause queries.
 *
 * Every path that puts the board to sleep (scheduled window, early RTC-drift
 * wake-up, manual power-off with the button) goes through DeepSleep::enter(),
 * so the power button is ALWAYS armed as a wake-up source.
 *
 * Wake-up sources:
 *  - EXT1, level LOW on the power button pin. Only LP GPIOs (GPIO0-7) can wake
 *    the ESP32-C6 from deep sleep. The digital pull-up is lost while sleeping,
 *    so the LP (RTC) pull-up is enabled and the RTC_PERIPH power domain is kept
 *    on to stop the pin from floating.
 *  - Optional RTC timer (end of the scheduled sleep window).
 */
#pragma once

#include <Arduino.h>

namespace DeepSleep {

/** True if the last reset was a wake-up from deep sleep by the power button. */
bool wokeByButton();

/** True if the last reset was a wake-up from deep sleep by the RTC timer. */
bool wokeByTimer();

/**
 * Wait until the button is released (otherwise the LOW level would wake the
 * chip again at once), arm the wake-up sources and enter deep sleep.
 *
 * @param timerSec Seconds until the timer wake-up; 0 = button wake-up only.
 */
[[noreturn]] void enter(uint32_t timerSec);

}  // namespace DeepSleep
