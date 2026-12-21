/**
 * @file command_parser.h
 * @brief Parses the plain-text protocol received over BLE into a Command.
 *
 * Protocol (case-insensitive, tokens separated by spaces):
 *
 *   <target> on                    target = red | yellow | blue | all
 *   <target> off
 *   <target> blink [period_ms]     default period 1000 ms
 *   <target> bright <0-100>
 *   time <epoch_utc> [utc_offset_min]   e.g. "time 1764424000 60"
 *   sleep <start_hour> <end_hour>  sleep window, local time, e.g. "sleep 23 7"
 *   sleep off                      disable the sleep window
 *   status                         request a full status report
 *
 * PC signals (what is in use; the board decides what to show):
 *
 *   <signal> on|off                signal = mic | cam | dnd
 *   cfg <signal> <led|none> <on|blink> [period_ms] [bright 0-100] [duration_s]
 *                                  what to show for a signal (saved to NVS)
 *   cfg timeout <s>                drop a signal not refreshed in <s> (0 = never)
 *
 * The parser is pure (no hardware access), so it is easy to unit test.
 */
#pragma once

#include <Arduino.h>
#include "led_controller.h"
#include "signal_manager.h"

/** Every action the firmware understands. */
enum class CommandType : uint8_t {
    Invalid,
    LedOn,
    LedOff,
    LedBlink,
    LedBright,
    SetTime,
    SetSchedule,
    DisableSchedule,
    Status,
    SignalSet,      // "mic on": value = 1 / 0.
    SignalCfg,      // "cfg mic red blink 500 80 0".
    SignalTimeout,  // "cfg timeout 120": value = seconds.
};

/** Result of parsing one text line. Unused fields are left at defaults. */
struct Command {
    CommandType type      = CommandType::Invalid;
    bool        allLeds   = false;         // Target is "all".
    LedId       led       = LedId::Red;    // Valid when allLeds == false.
    uint32_t    value     = 0;             // Period ms / brightness %.
    int64_t     epoch     = 0;             // SetTime: seconds since 1970 UTC.
    int32_t     tzOffsetMin = 0;           // SetTime: local = UTC + offset.
    uint8_t     startHour = 0;             // SetSchedule.
    uint8_t     endHour   = 0;             // SetSchedule.
    SignalId    signal    = SignalId::Mic; // SignalSet / SignalConfig.
    SignalConfig sigCfg;                   // SignalConfig.
    const char* error     = nullptr;       // Reason when type == Invalid.
};

namespace CommandParser {
    /** Parse a NUL-terminated line. Never throws; check Command::type. */
    Command parse(const char* line);
}
