/**
 * @file power_manager.cpp
 * @brief esp_pm configuration and task-notification based loop waiting.
 */
#include "power_manager.h"
#include "config.h"
#include "event_log.h"

#include <esp_pm.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace {

TaskHandle_t gLoopTask   = nullptr;
bool         gLightSleep = false;

}  // namespace

namespace PowerManager {

void begin() {
    gLoopTask = xTaskGetCurrentTaskHandle();  // setup() and loop() share a task.

#if CONFIG_PM_ENABLE
    esp_pm_config_t pm = {};
    pm.max_freq_mhz       = cfg::CPU_FREQ_MHZ;
    pm.min_freq_mhz       = cfg::CPU_MIN_FREQ_MHZ;
    pm.light_sleep_enable = cfg::LIGHT_SLEEP_ENABLED;

    esp_err_t err = esp_pm_configure(&pm);
    if (err == ESP_OK) {
        gLightSleep = cfg::LIGHT_SLEEP_ENABLED;
        EventLog::add(EventSource::Sys, EventKind::Info, "power: CPU %lu-%lu MHz, light sleep %s",
                      static_cast<unsigned long>(cfg::CPU_MIN_FREQ_MHZ),
                      static_cast<unsigned long>(cfg::CPU_FREQ_MHZ),
                      gLightSleep ? "on (not while USB is attached)" : "off (config)");
        return;
    }
    // Typically ESP_ERR_NOT_SUPPORTED: light sleep without tickless idle.
    pm.light_sleep_enable = false;
    const esp_err_t dfsErr = esp_pm_configure(&pm);
    EventLog::add(EventSource::Sys, EventKind::Error, "power: light sleep unavailable (%s), DFS %s",
                  esp_err_to_name(err), dfsErr == ESP_OK ? "on" : "off");
    if (dfsErr == ESP_OK) return;
#else
    EventLog::add(EventSource::Sys, EventKind::Error,
                  "power: framework built without CONFIG_PM_ENABLE, no light sleep");
#endif
    setCpuFrequencyMhz(cfg::CPU_FREQ_MHZ);
}

bool lightSleepActive() {
    return gLightSleep;
}

void waitForWork(uint32_t maxMs) {
    if (maxMs == 0) {
        taskYIELD();
        return;
    }
    // Clears the notification: wake-ups that arrived while loop() was running
    // end the wait at once, so nothing is lost.
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(maxMs));
}

void wakeLoop() {
    if (gLoopTask) xTaskNotifyGive(gLoopTask);
}

void IRAM_ATTR wakeLoopFromIsr() {
    if (!gLoopTask) return;
    BaseType_t higherPrio = pdFALSE;
    vTaskNotifyGiveFromISR(gLoopTask, &higherPrio);
    portYIELD_FROM_ISR(higherPrio);
}

}  // namespace PowerManager
