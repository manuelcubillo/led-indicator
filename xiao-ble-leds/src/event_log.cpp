/**
 * @file event_log.cpp
 * @brief Ring buffer implementation guarded by a FreeRTOS mutex.
 */
#include "event_log.h"

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <stdarg.h>

namespace {

Event             gEvents[cfg::EVENT_LOG_SIZE];
size_t            gHead  = 0;   // Next slot to write.
size_t            gCount = 0;
uint32_t          gSeq   = 0;
SemaphoreHandle_t gLock  = nullptr;

struct Guard {
    Guard()  { if (gLock) xSemaphoreTake(gLock, portMAX_DELAY); }
    ~Guard() { if (gLock) xSemaphoreGive(gLock); }
};

}  // namespace

namespace EventLog {

void begin() {
    if (!gLock) gLock = xSemaphoreCreateMutex();
}

void add(EventSource src, EventKind kind, const char* fmt, ...) {
    char text[cfg::EVENT_TEXT_LEN];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof(text), fmt, ap);
    va_end(ap);

    const uint32_t now = millis();
    {
        Guard g;
        Event& e = gEvents[gHead];
        e.seq  = ++gSeq;
        e.ms   = now;
        e.src  = src;
        e.kind = kind;
        strncpy(e.text, text, sizeof(e.text) - 1);
        e.text[sizeof(e.text) - 1] = '\0';
        gHead = (gHead + 1) % cfg::EVENT_LOG_SIZE;
        if (gCount < cfg::EVENT_LOG_SIZE) ++gCount;
    }

    // e.g. "[   12.345] BLE RX     red on"
    LOG("[%7lu.%03lu] %-3s %-6s %s\n", static_cast<unsigned long>(now / 1000),
        static_cast<unsigned long>(now % 1000), sourceName(src), kindName(kind), text);
}

uint32_t lastSeq() {
    Guard g;
    return gSeq;
}

void forEachSince(uint32_t since, const std::function<void(const Event&)>& fn) {
    Guard g;
    const size_t oldest = (gHead + cfg::EVENT_LOG_SIZE - gCount) % cfg::EVENT_LOG_SIZE;
    for (size_t i = 0; i < gCount; ++i) {
        const Event& e = gEvents[(oldest + i) % cfg::EVENT_LOG_SIZE];
        if (e.seq > since) fn(e);
    }
}

const char* sourceName(EventSource s) {
    switch (s) {
        case EventSource::Ble: return "BLE";
        case EventSource::Web: return "WEB";
        default:               return "SYS";
    }
}

const char* kindName(EventKind k) {
    switch (k) {
        case EventKind::Rx:     return "RX";
        case EventKind::Tx:     return "TX";
        case EventKind::Action: return "ACTION";
        case EventKind::Error:  return "ERROR";
        default:                return "INFO";
    }
}

}  // namespace EventLog
