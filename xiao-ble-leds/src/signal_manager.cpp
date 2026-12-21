/**
 * @file signal_manager.cpp
 * @brief PC signal -> LED mapping, expiry and NVS persistence.
 */
#include "signal_manager.h"
#include "config.h"
#include "event_log.h"

#include <Preferences.h>
#include <string.h>

namespace {

constexpr const char* kNvsNamespace = "signals";
constexpr uint8_t     kNvsVersion   = 1;

/** On-flash record: fixed layout, independent of SignalConfig's padding. */
struct __attribute__((packed)) StoredConfig {
    uint8_t  led;
    uint8_t  mode;
    uint32_t periodMs;
    uint8_t  brightness;
    uint32_t durationS;
};

const char* const kNames[SignalManager::kCount] = { "mic", "cam", "dnd" };

/** Defaults: one LED per signal, steady, full brightness. */
SignalConfig defaultConfig(SignalId id) {
    SignalConfig c;
    switch (id) {
        case SignalId::Mic: c.led = static_cast<uint8_t>(LedId::Red);    break;
        case SignalId::Cam: c.led = static_cast<uint8_t>(LedId::Blue);   break;
        case SignalId::Dnd: c.led = static_cast<uint8_t>(LedId::Yellow); break;
        default: break;
    }
    return c;
}

/** Bring untrusted values (flash or protocol) into range. */
SignalConfig sanitize(SignalConfig c) {
    if (c.led >= static_cast<uint8_t>(LedId::Count)) c.led = SignalConfig::kNoLed;
    if (c.mode != LedMode::Blink) c.mode = LedMode::On;
    c.periodMs   = constrain(c.periodMs, cfg::BLINK_MIN_MS, cfg::BLINK_MAX_MS);
    c.brightness = min<uint8_t>(c.brightness, 100);
    c.durationS  = min<uint32_t>(c.durationS, SignalManager::kMaxDurationS);
    return c;
}

}  // namespace

void SignalManager::begin(LedController& leds) {
    _leds = &leds;
    for (size_t i = 0; i < kCount; ++i) _cfg[i] = defaultConfig(static_cast<SignalId>(i));

    Preferences prefs;
    prefs.begin(kNvsNamespace, /*readOnly=*/false);
    if (prefs.getUChar("ver", 0) == kNvsVersion) {
        StoredConfig stored[kCount];
        if (prefs.getBytes("cfg", stored, sizeof(stored)) == sizeof(stored)) {
            for (size_t i = 0; i < kCount; ++i) {
                SignalConfig c;
                c.led        = stored[i].led;
                c.mode       = static_cast<LedMode>(stored[i].mode);
                c.periodMs   = stored[i].periodMs;
                c.brightness = stored[i].brightness;
                c.durationS  = stored[i].durationS;
                _cfg[i] = sanitize(c);
            }
        }
        _timeoutS = min<uint32_t>(prefs.getUInt("timeout", _timeoutS), kMaxTimeoutS);
    }
    prefs.end();
}

void SignalManager::set(SignalId id, bool on) {
    Status& s = _st[idx(id)];
    const uint32_t now = millis();
    if (on) {
        if (!s.active) s.sinceMs = now;  // A refresh does not restart the duration.
        s.active    = true;
        s.refreshMs = now;
    } else {
        s.active = false;
    }
}

void SignalManager::configure(SignalId id, const SignalConfig& c) {
    _cfg[idx(id)] = sanitize(c);
    persist();
}

void SignalManager::setTimeout(uint32_t seconds) {
    _timeoutS = min<uint32_t>(seconds, kMaxTimeoutS);
    persist();
}

bool SignalManager::shown(SignalId id) const {
    const Status& s = _st[idx(id)];
    const SignalConfig& c = _cfg[idx(id)];
    if (!s.active || c.led == SignalConfig::kNoLed) return false;
    return c.durationS == 0 || millis() - s.sinceMs < c.durationS * 1000UL;
}

uint8_t SignalManager::update() {
    const uint32_t now = millis();
    for (size_t i = 0; i < kCount; ++i) {
        Status& s = _st[i];
        if (s.active && _timeoutS > 0 && now - s.refreshMs > _timeoutS * 1000UL) {
            s.active = false;
            EventLog::add(EventSource::Sys, EventKind::Action,
                          "%s: no news from the PC for %lu s -> treated as off",
                          kNames[i], static_cast<unsigned long>(_timeoutS));
        }
        const bool isShown = shown(static_cast<SignalId>(i));
        if (s.wasShown && !isShown && s.active && _cfg[i].durationS > 0) {
            EventLog::add(EventSource::Sys, EventKind::Action, "%s: %lu s shown, LED released",
                          kNames[i], static_cast<unsigned long>(_cfg[i].durationS));
        }
        s.wasShown = isShown;
    }
    return apply();
}

uint8_t SignalManager::apply() {
    if (!_leds) return 0;
    uint8_t changed = 0;

    for (uint8_t l = 0; l < static_cast<uint8_t>(LedId::Count); ++l) {
        const LedId led = static_cast<LedId>(l);
        const uint8_t bit = 1u << l;

        // Highest-priority shown signal that uses this LED.
        const SignalConfig* win = nullptr;
        for (size_t i = 0; i < kCount && !win; ++i) {
            if (_cfg[i].led == l && shown(static_cast<SignalId>(i))) win = &_cfg[i];
        }

        const LedState& st = _leds->state(led);
        if (win) {
            // Only touch the LED when something differs: re-applying a blink
            // on every refresh would restart its cycle.
            const bool same = st.mode == win->mode && st.brightness == win->brightness &&
                              (win->mode != LedMode::Blink || st.blinkPeriod == win->periodMs);
            if (!same) {
                _leds->setBrightness(led, win->brightness);
                if (win->mode == LedMode::Blink) _leds->setBlink(led, win->periodMs);
                else                             _leds->setMode(led, LedMode::On);
                changed |= bit;
            }
            _owned |= bit;
        } else if (_owned & bit) {
            _owned &= ~bit;
            if (st.mode != LedMode::Off) {
                _leds->setMode(led, LedMode::Off);
                changed |= bit;
            }
        }
    }
    return changed;
}

const char* SignalManager::name(SignalId id) {
    return id < SignalId::Count ? kNames[idx(id)] : "?";
}

bool SignalManager::parse(const char* s, SignalId& out) {
    for (size_t i = 0; i < kCount; ++i) {
        if (strcmp(s, kNames[i]) == 0) {
            out = static_cast<SignalId>(i);
            return true;
        }
    }
    return false;
}

void SignalManager::persist() const {
    StoredConfig stored[kCount];
    for (size_t i = 0; i < kCount; ++i) {
        stored[i].led        = _cfg[i].led;
        stored[i].mode       = static_cast<uint8_t>(_cfg[i].mode);
        stored[i].periodMs   = _cfg[i].periodMs;
        stored[i].brightness = _cfg[i].brightness;
        stored[i].durationS  = _cfg[i].durationS;
    }
    Preferences prefs;
    prefs.begin(kNvsNamespace, /*readOnly=*/false);
    prefs.putBytes("cfg", stored, sizeof(stored));
    prefs.putUInt("timeout", _timeoutS);
    prefs.putUChar("ver", kNvsVersion);
    prefs.end();
}
