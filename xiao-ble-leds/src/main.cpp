/**
 * @file main.cpp
 * @brief Application entry point: wires the modules together.
 *
 *   PC (Python / Web Bluetooth)          Browser (Wi-Fi)
 *        |  text commands over BLE            |  HTTP /api/cmd
 *        v                                    v
 *   BleLink --queue--> loop() <------------ WebUi
 *                        |--CommandParser--> LedController
 *                        |-----------------> SignalManager --> LedController
 *                        |-----------------> SleepScheduler --> DeepSleep
 *   PowerButton --(short/long press)--> loop() --(power off)--> DeepSleep
 *   BatteryMonitor --(periodic)--> BleLink (Battery Level notify)
 *                  \--> ChargeMonitor --> charging blink on the dnd LED (+ USB host)
 *                  \--> BatteryAlerts --> low-battery pattern on the dnd LED
 *                                     \--> Notifier (ntfy.sh over Wi-Fi)
 *
 *   Every received command, action and reply is recorded in EventLog, which
 *   prints to Serial and feeds the web monitor page.
 *
 *   Power: loop() does not spin. After each pass it blocks until the next
 *   thing that is due (blink edge, low-battery pattern step, slow checks) or
 *   until a BLE command / button press wakes it; meanwhile the chip is in
 *   automatic light sleep (PowerManager).
 */
#include <Arduino.h>
#include <esp_sleep.h>

#include "config.h"
#include "battery_alerts.h"
#include "battery_monitor.h"
#include "ble_link.h"
#include "charge_monitor.h"
#include "command_parser.h"
#include "deep_sleep.h"
#include "event_log.h"
#include "led_controller.h"
#include "notifier.h"
#include "power_button.h"
#include "power_manager.h"
#include "signal_manager.h"
#include "sleep_scheduler.h"
#include "web_ui.h"

namespace {

LedController  gLeds;
SignalManager  gSignals;
BatteryMonitor gBattery;
BatteryAlerts  gBatteryAlerts;
ChargeMonitor  gCharge;
Notifier       gNotifier;
BleLink        gBle;
SleepScheduler gScheduler;
PowerButton    gButton;
WebUi          gWeb;

uint32_t gLastBatteryMs  = 0;
uint32_t gLastScheduleMs = 0;

constexpr int8_t kNoLed = -1;
int8_t gIndicatorLed = kNoLed;  // LED currently overridden by the charging / low-battery pattern.

// Power button diagnostics shown on the web monitor.
bool     gButtonWasPressed = false;  // Debounced state on the previous loop.
uint32_t gButtonDownMs     = 0;      // When the current press started.
uint32_t gButtonPresses    = 0;      // Debounced presses since boot.

// -----------------------------------------------------------------------------
// Hardware helpers
// -----------------------------------------------------------------------------

/** Route the RF switch of the XIAO ESP32-C6 to the selected antenna. */
void selectAntenna() {
    pinMode(cfg::PIN_RF_SWITCH_EN, OUTPUT);
    digitalWrite(cfg::PIN_RF_SWITCH_EN, LOW);
    delay(10);
    pinMode(cfg::PIN_RF_ANT_SELECT, OUTPUT);
    digitalWrite(cfg::PIN_RF_ANT_SELECT, cfg::USE_EXTERNAL_ANTENNA ? HIGH : LOW);
}

// -----------------------------------------------------------------------------
// Status reporting
// -----------------------------------------------------------------------------

/** Send a reply line to the BLE client and record it in the event log. */
void reply(const char* line) {
    EventLog::add(EventSource::Ble, EventKind::Tx, "%s%s", line,
                  gBle.isConnected() ? "" : "  (no BLE client)");
    gBle.sendStatus(line);
}

const char* modeName(LedMode m) {
    switch (m) {
        case LedMode::On:    return "on";
        case LedMode::Blink: return "blink";
        default:             return "off";
    }
}

/** Send one "LED ..." line for a single LED. */
void reportLed(LedId id) {
    const LedState& s = gLeds.state(id);
    char line[64];
    snprintf(line, sizeof(line), "LED %s %s %u%% %lums", LedController::name(id),
             modeName(s.mode), s.brightness, static_cast<unsigned long>(s.blinkPeriod));
    reply(line);
}

void reportBattery() {
    char line[32];
    snprintf(line, sizeof(line), "BAT %umV %u%%", gBattery.millivolts(), gBattery.percent());
    reply(line);
}

void reportSchedule() {
    char line[64], when[24];
    gScheduler.formatLocalTime(when, sizeof(when));
    if (gScheduler.scheduleEnabled()) {
        snprintf(line, sizeof(line), "SCHED %02u-%02u on, time %s",
                 gScheduler.startHour(), gScheduler.endHour(), when);
    } else {
        snprintf(line, sizeof(line), "SCHED off, time %s", when);
    }
    reply(line);
}

/** LED name for a signal configuration ("none" if it shows nothing). */
const char* signalLedName(const SignalConfig& c) {
    return c.led == SignalConfig::kNoLed ? "none" : LedController::name(static_cast<LedId>(c.led));
}

/** "SIG mic on -> red blink 500ms 80% 0s" */
void reportSignal(SignalId id) {
    const SignalConfig& c = gSignals.config(id);
    char line[80];
    snprintf(line, sizeof(line), "SIG %s %s -> %s %s %lums %u%% %lus", SignalManager::name(id),
             gSignals.active(id) ? "on" : "off", signalLedName(c), modeName(c.mode),
             static_cast<unsigned long>(c.periodMs), c.brightness,
             static_cast<unsigned long>(c.durationS));
    reply(line);
}

void reportSignalTimeout() {
    char line[32];
    snprintf(line, sizeof(line), "SIG timeout %lus", static_cast<unsigned long>(gSignals.timeoutS()));
    reply(line);
}

/** Report every LED set in a (1 << LedId) bitmask. */
void reportLeds(uint8_t mask) {
    for (uint8_t i = 0; i < static_cast<uint8_t>(LedId::Count); ++i) {
        if (mask & (1u << i)) reportLed(static_cast<LedId>(i));
    }
}

void reportAll() {
    reportLeds(0xFF);
    for (uint8_t i = 0; i < static_cast<uint8_t>(SignalId::Count); ++i) {
        reportSignal(static_cast<SignalId>(i));
    }
    reportSignalTimeout();
    reportBattery();
    reportSchedule();
}

// -----------------------------------------------------------------------------
// Command execution
// -----------------------------------------------------------------------------

/** Human-readable description of what a valid command will do. */
void describe(const Command& cmd, EventSource src) {
    const char* target = cmd.allLeds ? "all LEDs" : LedController::name(cmd.led);
    switch (cmd.type) {
        case CommandType::LedOn:
            EventLog::add(src, EventKind::Action, "%s -> ON (steady)", target); break;
        case CommandType::LedOff:
            EventLog::add(src, EventKind::Action, "%s -> OFF", target); break;
        case CommandType::LedBlink: {
            const uint32_t p = constrain(cmd.value, cfg::BLINK_MIN_MS, cfg::BLINK_MAX_MS);
            EventLog::add(src, EventKind::Action, "%s -> BLINK, period %lu ms%s", target,
                          static_cast<unsigned long>(p), p != cmd.value ? " (clamped)" : "");
            break;
        }
        case CommandType::LedBright:
            EventLog::add(src, EventKind::Action, "%s -> brightness %lu %%", target,
                          static_cast<unsigned long>(cmd.value));
            break;
        case CommandType::SetTime:
            EventLog::add(src, EventKind::Action, "clock set: epoch %lld, UTC%+ld min",
                          static_cast<long long>(cmd.epoch), static_cast<long>(cmd.tzOffsetMin));
            break;
        case CommandType::SetSchedule:
            EventLog::add(src, EventKind::Action, "sleep window set: %02u:00 -> %02u:00 (saved to NVS)",
                          cmd.startHour, cmd.endHour);
            break;
        case CommandType::DisableSchedule:
            EventLog::add(src, EventKind::Action, "sleep window disabled (saved to NVS)"); break;
        case CommandType::Status:
            EventLog::add(src, EventKind::Action, "status report requested"); break;
        case CommandType::SignalSet:
            EventLog::add(src, EventKind::Action, "signal %s -> %s", SignalManager::name(cmd.signal),
                          cmd.value ? "IN USE" : "released");
            break;
        case CommandType::SignalCfg: {
            const SignalConfig& c = cmd.sigCfg;
            EventLog::add(src, EventKind::Action, "signal %s shows: %s %s %lu ms %u %% %lu s (saved to NVS)",
                          SignalManager::name(cmd.signal), signalLedName(c), modeName(c.mode),
                          static_cast<unsigned long>(c.periodMs), c.brightness,
                          static_cast<unsigned long>(c.durationS));
            break;
        }
        case CommandType::SignalTimeout:
            EventLog::add(src, EventKind::Action, "signal timeout %lu s (saved to NVS)",
                          static_cast<unsigned long>(cmd.value));
            break;
        default: break;
    }
}

/** Apply an LED command to one LED. */
void applyLedCommand(const Command& cmd, LedId id) {
    switch (cmd.type) {
        case CommandType::LedOn:     gLeds.setMode(id, LedMode::On);  break;
        case CommandType::LedOff:    gLeds.setMode(id, LedMode::Off); break;
        case CommandType::LedBlink:  gLeds.setBlink(id, cmd.value);   break;
        case CommandType::LedBright: gLeds.setBrightness(id, static_cast<uint8_t>(cmd.value)); break;
        default: break;
    }
    reportLed(id);
}

/** Parse and execute one text line received from a client. */
void handleCommand(const char* text, EventSource src) {
    EventLog::add(src, EventKind::Rx, "\"%s\" (%u bytes)", text, static_cast<unsigned>(strlen(text)));
    const Command cmd = CommandParser::parse(text);
    if (cmd.type == CommandType::Invalid) {
        EventLog::add(src, EventKind::Error, "rejected: %s", cmd.error ? cmd.error : "invalid");
    } else {
        describe(cmd, src);
    }

    switch (cmd.type) {
        case CommandType::LedOn:
        case CommandType::LedOff:
        case CommandType::LedBlink:
        case CommandType::LedBright:
            if (cmd.allLeds) {
                for (uint8_t i = 0; i < static_cast<uint8_t>(LedId::Count); ++i) {
                    applyLedCommand(cmd, static_cast<LedId>(i));
                }
            } else {
                applyLedCommand(cmd, cmd.led);
            }
            break;

        case CommandType::SetTime:
            gScheduler.setTime(cmd.epoch, cmd.tzOffsetMin);
            reportSchedule();
            break;

        case CommandType::SetSchedule:
            gScheduler.setSchedule(cmd.startHour, cmd.endHour);
            reportSchedule();
            break;

        case CommandType::DisableSchedule:
            gScheduler.disableSchedule();
            reportSchedule();
            break;

        case CommandType::Status:
            reportAll();
            break;

        case CommandType::SignalSet:
            gSignals.set(cmd.signal, cmd.value != 0);
            // A periodic "on" refresh changes no LED: only the SIG line is sent.
            reportLeds(gSignals.apply());
            reportSignal(cmd.signal);
            break;

        case CommandType::SignalCfg:
            gSignals.configure(cmd.signal, cmd.sigCfg);
            reportLeds(gSignals.apply());
            reportSignal(cmd.signal);
            break;

        case CommandType::SignalTimeout:
            gSignals.setTimeout(cmd.value);
            reportSignalTimeout();
            break;

        case CommandType::Invalid:
        default: {
            char line[80];
            snprintf(line, sizeof(line), "ERR %s", cmd.error ? cmd.error : "invalid");
            reply(line);
            break;
        }
    }
}

// -----------------------------------------------------------------------------
// Periodic tasks
// -----------------------------------------------------------------------------

/** LED used by the charging / low-battery patterns: the one of the "dnd" signal, or yellow. */
LedId indicatorLed() {
    const SignalConfig& c = gSignals.config(SignalId::Dnd);
    return c.led == SignalConfig::kNoLed ? LedId::Yellow : static_cast<LedId>(c.led);
}

/** Run the battery state machine on the latest measurement. */
void checkBatteryAlerts() {
    const uint8_t pct = gBattery.percent();
    char text[64];
    switch (gBatteryAlerts.update(pct)) {
        case BatteryEvent::LowEntered:
            EventLog::add(EventSource::Sys, EventKind::Action,
                          "battery low (%u %%, %u mV): pattern on the %s LED", pct,
                          gBattery.millivolts(), LedController::name(indicatorLed()));
            snprintf(text, sizeof(text), "Led indicator low battery: %u%%", pct);
            gNotifier.send(text);
            break;
        case BatteryEvent::LowCleared:
            EventLog::add(EventSource::Sys, EventKind::Action, "battery no longer low (%u %%)", pct);
            break;
        default: break;
    }
}

void serviceBattery(uint32_t now) {
    if (now - gLastBatteryMs < cfg::BATTERY_PERIOD_MS) return;
    gLastBatteryMs = now;
    gBattery.sample();
    gBle.setBatteryLevel(gBattery.percent());
    gCharge.addSample(gBattery.millivolts());
    LOG("[bat] %u mV (%u %%)%s\n", gBattery.millivolts(), gBattery.percent(),
        gCharge.charging() ? " charging" : "");
    checkBatteryAlerts();
}

/** Track charging sessions (USB host polled here, trend fed by serviceBattery). */
void serviceCharge(uint32_t now) {
    const bool wasFull = gCharge.fullReached();
    switch (gCharge.update(now)) {
        case ChargeMonitor::Change::Started:
            EventLog::add(EventSource::Sys, EventKind::Action,
                          "charging (%s, %u mV): blinking the %s LED until the charge completes",
                          gCharge.usbHost() ? "USB host attached" : "voltage rising",
                          gBattery.millivolts(), LedController::name(indicatorLed()));
            break;
        case ChargeMonitor::Change::Stopped:
            EventLog::add(EventSource::Sys, EventKind::Action, "not charging any more (%u mV, %u %%)",
                          gBattery.millivolts(), gBattery.percent());
            break;
        default: break;
    }
    if (gCharge.fullReached() && !wasFull) {
        EventLog::add(EventSource::Sys, EventKind::Action,
                      "battery charge complete (%u mV held %u min): charging blink stopped",
                      gBattery.millivolts(),
                      static_cast<unsigned>(cfg::CHARGE_FULL_HOLD * cfg::BATTERY_PERIOD_MS / 60000));
        char text[64];
        snprintf(text, sizeof(text), "Led indicator battery charge completed: %u%%", gBattery.percent());
        gNotifier.send(text);
    }
}

/**
 * Drive the dnd LED indications. Charging (1 Hz blink) wins over the
 * low-battery pattern. While a pattern is lit / dark the LED is overridden;
 * when released it shows its normal state again (e.g. the dnd signal).
 */
void serviceIndicatorPattern(uint32_t now) {
    PatternState state = gCharge.pattern(now);
    if (state == PatternState::Released && !gCharge.charging()) state = gBatteryAlerts.pattern(now);
    const int8_t want = state == PatternState::Released
                            ? kNoLed : static_cast<int8_t>(indicatorLed());

    if (gIndicatorLed != kNoLed && gIndicatorLed != want) {
        gLeds.clearOverride(static_cast<LedId>(gIndicatorLed));
    }
    gIndicatorLed = want;
    if (want != kNoLed) gLeds.setOverride(static_cast<LedId>(want), state == PatternState::Lit);
}

void serviceSignals() {
    const uint8_t changed = gSignals.update();
    if (changed) reportLeds(changed);
}

void serviceSchedule(uint32_t now) {
    if (now - gLastScheduleMs < cfg::SCHEDULE_CHECK_MS) return;
    gLastScheduleMs = now;
    if (!gScheduler.shouldSleepNow()) return;

    // Tell the client why the link is about to drop, then sleep.
    EventLog::add(EventSource::Sys, EventKind::Info, "inside sleep window, entering deep sleep for %lu s",
                  static_cast<unsigned long>(gScheduler.secondsUntilWake()));
    char line[40];
    snprintf(line, sizeof(line), "SLEEP until %02u:00", gScheduler.endHour());
    reply(line);
    delay(cfg::SLEEP_NOTICE_MS);

    gLeds.allOff();
    gScheduler.enterDeepSleep();
}

// -----------------------------------------------------------------------------
// Power button
// -----------------------------------------------------------------------------

/** Long press: notify, confirm visually and sleep until the next press. */
[[noreturn]] void powerOff() {
    EventLog::add(EventSource::Sys, EventKind::Info,
                  "button long press: powering off (press the button to wake up)");
    gLeds.flashAll(cfg::POWER_OFF_FLASH_MS);
    reply("OFF");
    delay(cfg::SLEEP_NOTICE_MS);

    gLeds.allOff();
    DeepSleep::enter(0);  // Waits for the release; no timer wake-up.
}

/** Short press while awake: no action yet. Hook future features here. */
void onShortPress() {
    EventLog::add(EventSource::Sys, EventKind::Info, "button short press (no action assigned)");
}

/** Log every debounced press / release so the signal can be checked live. */
void traceButtonEdges() {
    const bool pressed = gButton.isPressed();
    if (pressed == gButtonWasPressed) return;
    gButtonWasPressed = pressed;

    const uint32_t now = millis();
    if (pressed) {
        gButtonDownMs = now;
        ++gButtonPresses;
        EventLog::add(EventSource::Sys, EventKind::Info, "button pressed (#%lu)",
                      static_cast<unsigned long>(gButtonPresses));
    } else {
        EventLog::add(EventSource::Sys, EventKind::Info, "button released after %lu ms",
                      static_cast<unsigned long>(now - gButtonDownMs));
    }
}

void serviceButton() {
    const ButtonEvent event = gButton.update();
    traceButtonEdges();  // Before acting: a long press never returns.
    switch (event) {
        case ButtonEvent::ShortPress: onShortPress(); break;
        case ButtonEvent::LongPress:  powerOff();     break;
        default: break;
    }
}

// -----------------------------------------------------------------------------
// Wi-Fi / web monitor
// -----------------------------------------------------------------------------

/** Should Wi-Fi be on now, according to cfg::WEB_UI_MODE? */
bool webWanted() {
    switch (cfg::WEB_UI_MODE) {
        case cfg::WebUiMode::Always:  return true;
        case cfg::WebUiMode::WhenUsb: return gCharge.usbHost();  // Debounced.
        default:                      return false;
    }
}

/** Start / stop Wi-Fi as needed, then serve HTTP and push notifications. */
void serviceWeb() {
    if (cfg::WEB_UI_MODE == cfg::WebUiMode::Off) return;
    const bool want = webWanted();
    if (want != gWeb.running()) {
        if (want) {
            EventLog::add(EventSource::Sys, EventKind::Info, "%s: starting Wi-Fi",
                          gCharge.usbHost() ? "USB host attached" : "web always on");
            gWeb.start();
        } else {
            EventLog::add(EventSource::Sys, EventKind::Info, "USB host gone: stopping Wi-Fi");
            gWeb.stop();
        }
        gBle.setFastAdvertising(want);
    }
    gWeb.handle();
    if (gWeb.running()) gNotifier.handle();
}

// -----------------------------------------------------------------------------
// Scheduling of loop()
// -----------------------------------------------------------------------------

/**
 * How long loop() may stay blocked: until the earliest LED change that is
 * due, never longer than IDLE_TICK_MS (signal timeouts, battery, schedule),
 * and in short steps while the button is held or the web server is up.
 * BLE commands and button presses cut the wait short (PowerManager).
 */
uint32_t msUntilNextWork(uint32_t now) {
    uint32_t wait = cfg::IDLE_TICK_MS;
    if (gWeb.running())      wait = min(wait, cfg::WEB_POLL_MS);
    if (gButton.busy())      wait = min(wait, cfg::BUTTON_POLL_MS);
    wait = min(wait, gLeds.msUntilNextChange(now));
    wait = min(wait, gBatteryAlerts.msUntilPatternChange(now));
    wait = min(wait, gCharge.msUntilPatternChange(now));
    return wait;
}

/**
 * Decide what to do right after boot depending on the wake-up cause:
 *  - button inside the sleep window -> stay awake until the window ends;
 *  - timer still inside the window (RTC drift) -> straight back to sleep,
 *    without spending energy on BLE initialisation.
 */
void handleWakeUp() {
    if (DeepSleep::wokeByButton()) {
        if (gScheduler.inSleepWindow()) {
            gScheduler.stayAwakeThisWindow();
            EventLog::add(EventSource::Sys, EventKind::Info,
                          "woken by button inside the sleep window: staying awake until %02u:00",
                          gScheduler.endHour());
        } else {
            EventLog::add(EventSource::Sys, EventKind::Info, "woken by button");
        }
    } else if (DeepSleep::wokeByTimer() && gScheduler.inSleepWindow()) {
        gScheduler.enterDeepSleep();
    }
}

// -----------------------------------------------------------------------------
// Web monitor: device state as JSON members
// -----------------------------------------------------------------------------

void appendStateJson(String& json) {
    char peer[24];
    gBle.peerAddress(peer, sizeof(peer));
    json += "\"ble\":{\"connected\":";
    json += gBle.isConnected() ? "true" : "false";
    json += ",\"peer\":";
    jsonString(json, peer);
    json += "},\"leds\":[";
    for (uint8_t i = 0; i < static_cast<uint8_t>(LedId::Count); ++i) {
        const LedId id = static_cast<LedId>(i);
        const LedState& st = gLeds.state(id);
        if (i) json += ',';
        json += "{\"name\":";       jsonString(json, LedController::name(id));
        json += ",\"mode\":";       jsonString(json, modeName(st.mode));
        json += ",\"brightness\":"; json += st.brightness;
        json += ",\"period_ms\":";  json += st.blinkPeriod;
        json += '}';
    }
    char when[24];
    gScheduler.formatLocalTime(when, sizeof(when));
    json += "],\"signals\":{\"timeout_s\":";
    json += gSignals.timeoutS();
    json += ",\"list\":[";
    for (uint8_t i = 0; i < static_cast<uint8_t>(SignalId::Count); ++i) {
        const SignalId id = static_cast<SignalId>(i);
        const SignalConfig& c = gSignals.config(id);
        if (i) json += ',';
        json += "{\"name\":";        jsonString(json, SignalManager::name(id));
        json += ",\"active\":";      json += gSignals.active(id) ? "true" : "false";
        json += ",\"shown\":";       json += gSignals.shown(id) ? "true" : "false";
        json += ",\"led\":";         jsonString(json, signalLedName(c));
        json += ",\"mode\":";        jsonString(json, modeName(c.mode));
        json += ",\"period_ms\":";   json += c.periodMs;
        json += ",\"brightness\":";  json += c.brightness;
        json += ",\"duration_s\":";  json += c.durationS;
        json += '}';
    }
    json += "]},\"battery\":{\"mv\":";
    json += gBattery.millivolts();
    json += ",\"pct\":";
    json += gBattery.percent();
    json += ",\"low\":";
    json += gBatteryAlerts.low() ? "true" : "false";
    json += ",\"charging\":";
    json += gCharge.charging() ? "true" : "false";
    json += ",\"notify_pending\":";
    json += gNotifier.pending();
    json += "},\"fw\":{\"version\":";
    jsonString(json, cfg::FW_VERSION);
    json += ",\"date\":";
    jsonString(json, cfg::FW_DATE);
    json += "},\"schedule\":{\"enabled\":";
    json += gScheduler.scheduleEnabled() ? "true" : "false";
    json += ",\"start\":";
    json += gScheduler.startHour();
    json += ",\"end\":";
    json += gScheduler.endHour();
    json += ",\"time\":";
    jsonString(json, when);
    // Internal die sensor: chip temperature, typically several degrees above
    // ambient (more with Wi-Fi active). Cached so page polls stay cheap.
    static float    tempC    = NAN;
    static uint32_t tempAtMs = 0;
    if (isnan(tempC) || millis() - tempAtMs > 5000) {
        tempC    = temperatureRead();
        tempAtMs = millis();
    }
    json += "},\"chip\":{\"temp_c\":";
    json += isnan(tempC) ? String("null") : String(tempC, 1);
    json += "},\"button\":{\"pressed\":";
    json += gButton.isPressed() ? "true" : "false";
    json += ",\"presses\":";
    json += gButtonPresses;
    json += '}';
}

}  // namespace

// =============================================================================
// Arduino entry points
// =============================================================================

void setup() {
#if APP_DEBUG_LOG
    Serial.begin(115200);
    delay(200);  // Give the USB-CDC port a moment to enumerate.
#endif
    EventLog::begin();
    EventLog::add(EventSource::Sys, EventKind::Info, "boot: %s fw %s (%s), wake causes 0x%08lx",
                  cfg::BLE_DEVICE_NAME, cfg::FW_VERSION, cfg::FW_DATE,
                  static_cast<unsigned long>(esp_sleep_get_wakeup_causes()));
    PowerManager::begin();  // Before the button: its ISR wakes the loop task.

    // Start sampling the button early: a press still held from the wake-up
    // is captured here and ignored.
    gButton.begin();
    gButtonWasPressed = gButton.isPressed();  // The wake-up press is not traced.
    gScheduler.begin();
    handleWakeUp();

    selectAntenna();
    gLeds.begin();
    gSignals.begin(gLeds);
    gBattery.begin();
    gCharge.addSample(gBattery.millivolts());
    checkBatteryAlerts();  // A low battery is shown from boot.
    gBle.begin();
    gBle.setBatteryLevel(gBattery.percent());

    if (cfg::WEB_UI_MODE != cfg::WebUiMode::Off) {
        gWeb.begin(appendStateJson,
                   [](const char* text) { handleCommand(text, EventSource::Web); });
    }

    gLastBatteryMs = gLastScheduleMs = millis();
}

void loop() {
    char text[cfg::CMD_MAX_LEN + 1];
    while (gBle.popCommand(text, sizeof(text))) {
        handleCommand(text, EventSource::Ble);
    }

    const uint32_t now = millis();
    serviceButton();
    serviceSignals();
    gLeds.update();
    serviceBattery(now);
    serviceCharge(now);
    serviceIndicatorPattern(now);
    serviceWeb();
    serviceSchedule(now);

    // Block until the next deadline; the chip light-sleeps meanwhile.
    if (!gButton.busy()) gButton.armWake();
    PowerManager::waitForWork(msUntilNextWork(millis()));
}
