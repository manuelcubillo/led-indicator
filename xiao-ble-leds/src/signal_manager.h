/**
 * @file signal_manager.h
 * @brief Turns "what is in use on the PC" (microphone, camera, do-not-disturb)
 *        into LED output, following a per-signal configuration.
 *
 * The PC only reports state ("mic on", "cam off"...). What the board shows for
 * each signal (LED, steady/blink, period, brightness, how long) is configured
 * here, from the web page or with the "cfg" command, and persisted in NVS.
 *
 * Rules:
 *  - A signal is "active" between its "on" and "off" messages. The PC re-sends
 *    "on" periodically; if no "on" arrives within the timeout the signal is
 *    switched off (the PC may have crashed or gone to sleep).
 *  - It is "shown" while active and, if a duration is set, only during the
 *    first `durationS` seconds after it became active.
 *  - Several signals may share one LED: the first shown one in the order
 *    mic > cam > dnd wins.
 *  - The manager only switches off LEDs it switched on itself, so manual
 *    commands ("yellow on") on LEDs no signal uses are left alone.
 */
#pragma once

#include <Arduino.h>
#include "led_controller.h"

/** PC signals. The numeric value is the index and the priority (0 = highest). */
enum class SignalId : uint8_t { Mic = 0, Cam = 1, Dnd = 2, Count = 3 };

/** What to show while a signal is active. */
struct SignalConfig {
    static constexpr uint8_t kNoLed = 0xFF;

    uint8_t  led        = kNoLed;        // LedId index, or kNoLed = show nothing.
    LedMode  mode       = LedMode::On;   // On (steady) or Blink.
    uint32_t periodMs   = 1000;          // Blink full cycle.
    uint8_t  brightness = 100;           // Percent.
    uint32_t durationS  = 0;             // 0 = for as long as it is active.
};

class SignalManager {
public:
    static constexpr size_t   kCount          = static_cast<size_t>(SignalId::Count);
    static constexpr uint32_t kMaxDurationS   = 86400;
    static constexpr uint32_t kMaxTimeoutS    = 3600;

    /** Load the persisted configuration. Does not touch the LEDs yet. */
    void begin(LedController& leds);

    /** Signal reported in use (on) or released (off) by the PC. */
    void set(SignalId id, bool on);

    /** Replace one signal's configuration (persisted) and re-apply. */
    void configure(SignalId id, const SignalConfig& c);

    /** Seconds without an "on" refresh before an active signal is dropped. 0 = never. */
    void setTimeout(uint32_t seconds);

    /**
     * Expire timeouts/durations and sync the LEDs. Call from loop().
     * @return bitmask (1 << LedId) of LEDs whose state changed.
     */
    uint8_t update();

    /** Like update() but without expiring anything: just re-sync the LEDs. */
    uint8_t apply();

    const SignalConfig& config(SignalId id) const { return _cfg[idx(id)]; }
    bool     active(SignalId id) const { return _st[idx(id)].active; }
    bool     shown(SignalId id) const;
    uint32_t timeoutS() const { return _timeoutS; }

    /** Protocol name: "mic", "cam", "dnd". */
    static const char* name(SignalId id);
    /** Parse a protocol name. */
    static bool parse(const char* s, SignalId& out);

private:
    struct Status {
        bool     active    = false;
        uint32_t sinceMs   = 0;   // When it last went off -> on.
        uint32_t refreshMs = 0;   // Last "on" received.
        bool     wasShown  = false;
    };

    static size_t idx(SignalId id) { return static_cast<size_t>(id); }
    void persist() const;

    LedController* _leds = nullptr;
    SignalConfig   _cfg[kCount];
    Status         _st[kCount];
    uint32_t       _timeoutS = 120;
    uint8_t        _owned    = 0;  // LEDs currently driven by a signal (bitmask).
};
