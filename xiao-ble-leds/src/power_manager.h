/**
 * @file power_manager.h
 * @brief Dynamic frequency scaling + automatic light sleep, and the way the
 *        loop() task waits for work.
 *
 * With automatic light sleep the chip sleeps by itself whenever every task is
 * blocked; RAM, timers, the BLE connection and the LEDC outputs are kept.
 * So the firmware saves power simply by blocking loop() for as long as nothing
 * needs to happen:
 *
 *   loop() --waitForWork(ms)--> blocked --+--> timeout (next blink edge, ...)
 *                                         +--> wakeLoop()  (BLE command)
 *                                         +--> wakeLoopFromIsr() (button)
 *
 * Requires CONFIG_PM_ENABLE and CONFIG_FREERTOS_USE_TICKLESS_IDLE (see
 * custom_sdkconfig in platformio.ini). Without them begin() falls back to a
 * fixed CPU frequency and logs why, and waitForWork() still blocks normally.
 */
#pragma once

#include <Arduino.h>

namespace PowerManager {

/** Configure DFS / light sleep. Call from setup() (it records the loop task). */
void begin();

/** True if automatic light sleep could be enabled. */
bool lightSleepActive();

/** Block the loop task for up to maxMs, or until wakeLoop*() is called. */
void waitForWork(uint32_t maxMs);

/** Wake the loop task from another task (e.g. the NimBLE host). */
void wakeLoop();

/** Wake the loop task from an interrupt handler. */
void wakeLoopFromIsr();

}  // namespace PowerManager
