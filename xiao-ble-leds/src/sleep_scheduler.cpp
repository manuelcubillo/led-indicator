/**
 * @file sleep_scheduler.cpp
 * @brief Wall-clock handling, NVS persistence and the sleep window decision.
 */
#include "sleep_scheduler.h"
#include "config.h"
#include "deep_sleep.h"

#include <Preferences.h>
#include <sys/time.h>

namespace {

constexpr const char* kNvsNamespace = "sleepcfg";
constexpr uint32_t    kSecondsPerDay = 24UL * 3600UL;
constexpr uint32_t    kMinSleepSec   = 60;

}  // namespace

void SleepScheduler::begin() {
    Preferences prefs;
    // Opened read-write: a read-only open fails (and logs an error) on the
    // very first boot, when the namespace does not exist yet.
    prefs.begin(kNvsNamespace, /*readOnly=*/false);
    _enabled     = prefs.getBool("enabled", false);
    _start       = prefs.getUChar("start", 23);
    _end         = prefs.getUChar("end", 7);
    _tzOffsetMin = prefs.getInt("tz", 0);
    prefs.end();
}

void SleepScheduler::setTime(int64_t epochUtc, int32_t tzOffsetMin) {
    timeval tv{};
    tv.tv_sec  = static_cast<time_t>(epochUtc);
    tv.tv_usec = 0;
    settimeofday(&tv, nullptr);

    // Only touch flash when the offset actually changes (e.g. DST switch).
    if (tzOffsetMin != _tzOffsetMin) {
        _tzOffsetMin = tzOffsetMin;
        persist();
    }
}

void SleepScheduler::setSchedule(uint8_t startHour, uint8_t endHour) {
    _start   = startHour;
    _end     = endHour;
    _enabled = true;
    persist();
}

void SleepScheduler::disableSchedule() {
    _enabled = false;
    persist();
}

bool SleepScheduler::timeValid() const {
    return time(nullptr) >= cfg::MIN_VALID_EPOCH;
}

bool SleepScheduler::inSleepWindow() const {
    if (!_enabled || !timeValid()) return false;

    const uint32_t hour = (localNow() % kSecondsPerDay) / 3600;
    if (_start < _end) {
        return hour >= _start && hour < _end;   // e.g. 01 -> 06
    }
    return hour >= _start || hour < _end;       // wraps midnight, e.g. 23 -> 07
}

bool SleepScheduler::shouldSleepNow() {
    if (!inSleepWindow()) {
        if (_manualWake) LOG("[sleep] Left the sleep window: manual wake-up exception cleared\n");
        _manualWake = false;
        return false;
    }
    return !_manualWake;
}

uint32_t SleepScheduler::secondsUntilWake() const {
    const uint32_t nowSec  = localNow() % kSecondsPerDay;
    const uint32_t wakeSec = static_cast<uint32_t>(_end) * 3600UL;
    const uint32_t diff    = (wakeSec + kSecondsPerDay - nowSec) % kSecondsPerDay;
    return max(diff, kMinSleepSec);
}

void SleepScheduler::formatLocalTime(char* buf, size_t len) const {
    if (!timeValid()) {
        snprintf(buf, len, "unset");
        return;
    }
    // gmtime on the shifted value gives local wall-clock without needing TZ rules.
    const time_t local = static_cast<time_t>(localNow());
    tm t{};
    gmtime_r(&local, &t);
    strftime(buf, len, "%Y-%m-%d %H:%M", &t);
}

void SleepScheduler::enterDeepSleep() const {
    DeepSleep::enter(secondsUntilWake());
}

int64_t SleepScheduler::localNow() const {
    return static_cast<int64_t>(time(nullptr)) + static_cast<int64_t>(_tzOffsetMin) * 60;
}

void SleepScheduler::persist() const {
    Preferences prefs;
    prefs.begin(kNvsNamespace, /*readOnly=*/false);
    prefs.putBool("enabled", _enabled);
    prefs.putUChar("start", _start);
    prefs.putUChar("end", _end);
    prefs.putInt("tz", _tzOffsetMin);
    prefs.end();
}
