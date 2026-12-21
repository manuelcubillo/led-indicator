/**
 * @file event_log.h
 * @brief Thread-safe ring buffer of what the firmware receives and does.
 *
 * Every entry is also printed to the serial log, so the same trace is seen
 * in `pio device monitor` and on the embedded web page. Safe to call from
 * any FreeRTOS task (BLE host task, loop task).
 */
#pragma once

#include <Arduino.h>
#include <functional>

#include "config.h"

/** Where an event came from. */
enum class EventSource : uint8_t { Sys, Ble, Web };

/** What kind of event it is. */
enum class EventKind : uint8_t {
    Rx,     // Command received from a client.
    Tx,     // Reply sent back (BLE notify).
    Action, // What the firmware actually did with a command.
    Info,   // Connections, boot, Wi-Fi...
    Error,
};

struct Event {
    uint32_t    seq;
    uint32_t    ms;      // millis() when it happened.
    EventSource src;
    EventKind   kind;
    char        text[cfg::EVENT_TEXT_LEN];
};

namespace EventLog {

void begin();

/** printf-style: record one event and echo it to Serial. */
void add(EventSource src, EventKind kind, const char* fmt, ...)
    __attribute__((format(printf, 3, 4)));

/** Sequence number of the newest event (0 if none). */
uint32_t lastSeq();

/** Call `fn` for every stored event with seq > since, oldest first. */
void forEachSince(uint32_t since, const std::function<void(const Event&)>& fn);

const char* sourceName(EventSource s);
const char* kindName(EventKind k);

}  // namespace EventLog
