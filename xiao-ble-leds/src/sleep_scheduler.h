/**
 * @file sleep_scheduler.h
 * @brief Keeps wall-clock time (synced from the PC) and puts the board into
 *        deep sleep during a configurable daily window, e.g. 23:00 -> 07:00.
 *
 * Design notes:
 *  - The ESP32-C6 has no battery-backed RTC. Time is set by the BLE client
 *    on every connection and survives deep sleep, but NOT a power loss.
 *    While the clock is unknown the scheduler never sleeps.
 *  - The schedule and UTC offset are persisted in NVS (flash), so they
 *    survive reboots and power cycles.
 *  - The internal RTC oscillator drifts during long sleeps. If the board
 *    wakes slightly early it just goes back to sleep for the remainder;
 *    the next connection re-syncs the clock.
 *  - If the user wakes the board with the power button inside the window,
 *    stayAwakeThisWindow() suppresses sleeping until the window ends, so the
 *    next periodic check does not send it straight back to sleep. The
 *    exception lives in RAM only and is cleared once outside the window.
 *  - The actual sleep entry (and the button wake-up) is done by DeepSleep.
 */
#pragma once

#include <Arduino.h>
#include <time.h>

class SleepScheduler {
public:
    /** Load persisted schedule and UTC offset. */
    void begin();

    /** Set the system clock (UTC epoch) and the local UTC offset. */
    void setTime(int64_t epochUtc, int32_t tzOffsetMin);

    /** Enable the window [startHour, endHour) in local time. Wraps midnight. */
    void setSchedule(uint8_t startHour, uint8_t endHour);
    void disableSchedule();

    bool    timeValid()       const;
    bool    scheduleEnabled() const { return _enabled; }
    uint8_t startHour()       const { return _start; }
    uint8_t endHour()         const { return _end; }

    /** True if the clock is valid, the schedule is on and "now" is inside it. */
    bool inSleepWindow() const;

    /** Stay awake for the rest of the current window (manual wake-up). */
    void stayAwakeThisWindow() { _manualWake = true; }

    /**
     * Periodic decision: true if the board should go to sleep now, i.e. it is
     * inside the window and no manual wake-up exception is active. Clears the
     * exception once "now" is outside the window.
     */
    bool shouldSleepNow();

    /** Seconds from now until the end of the sleep window (>= 60). */
    uint32_t secondsUntilWake() const;

    /** Write local time "YYYY-MM-DD HH:MM" into buf, or "unset". */
    void formatLocalTime(char* buf, size_t len) const;

    /** Sleep until the end of the window (or the button). Does not return. */
    [[noreturn]] void enterDeepSleep() const;

private:
    /** Current local time in seconds (UTC epoch + offset). */
    int64_t localNow() const;
    void    persist() const;

    bool    _enabled  = false;
    uint8_t _start    = 23;
    uint8_t _end      = 7;
    int32_t _tzOffsetMin = 0;
    bool    _manualWake  = false;  // Woken by the button inside the window.
};
