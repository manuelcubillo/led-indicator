/**
 * @file web_ui.h
 * @brief Wi-Fi + small HTTP server that shows, live, what the firmware does.
 *
 *   GET  /                  monitor page (polls /api/state every second)
 *   GET  /api/state?since=N device state + events newer than seq N (JSON)
 *   POST /api/cmd  cmd=...  run a text command, same protocol as BLE
 *   POST /api/wifi ssid=...&pass=...  change the network to join (NVS)
 *
 * Wi-Fi: joins the network stored in NVS (edited from the page) or, until
 * one is stored, secrets::WIFI_STA_SSID. If that does not succeed
 * within WIFI_STA_TIMEOUT_MS it also starts its own access point
 * (cfg::WIFI_AP_SSID) and keeps retrying the station in the background:
 * routers with PMF may refuse a board that rebooted without saying goodbye
 * for a few minutes ("comeback time"). Without an SSID it is AP only.
 * Wi-Fi only runs between start() and stop(), so main.cpp can turn it on
 * while a PC is attached over USB and off on battery (cfg::WEB_UI_MODE).
 * All handlers run from loop() via handle(), i.e. in the same task that
 * executes BLE commands, so no extra locking is needed for device state.
 */
#pragma once

#include <Arduino.h>
#include <functional>

class WebUi {
public:
    /** Appends the device-specific JSON members (no surrounding braces). */
    using StateFn   = std::function<void(String& json)>;
    /** Executes one text command coming from the web page. */
    using CommandFn = std::function<void(const char* text)>;

    /** Load the credentials and register the HTTP routes. Wi-Fi stays off. */
    void begin(StateFn state, CommandFn command);

    /** Turn Wi-Fi on: join the network (or start the AP) and serve HTTP. */
    void start();
    /** Close the server and switch the Wi-Fi radio off. */
    void stop();
    bool running() const { return _running; }

    /** Drive Wi-Fi connection state and serve HTTP. Call from loop(). */
    void handle();

private:
    void loadCredentials();
    void saveCredentials() const;
    /** (Re)start the station with the current credentials. */
    void applyStation();
    void startAccessPoint();
    void registerRoutes();
    void startMdns();
    void handleStation();

    StateFn   _state;
    CommandFn _command;
    String    _ssid;                   // Network to join ("" = AP only).
    String    _pass;
    bool      _staConfigured = false;  // _ssid is not empty.
    bool      _applyPending  = false;  // New credentials: reconnect soon.
    uint32_t  _applyAtMs     = 0;
    bool      _staOnline     = false;  // Station connected and announced.
    uint32_t  _staStartMs    = 0;
    uint32_t  _staRetryMs    = 0;
    bool      _apUp          = false;
    bool      _mdnsUp        = false;
    bool      _running       = false;  // Between start() and stop().
};

/** Append `s` to `out` as a quoted, escaped JSON string. */
void jsonString(String& out, const char* s);
