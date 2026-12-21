/**
 * @file web_ui.cpp
 * @brief Wi-Fi bring-up (station with access-point fallback) and HTTP API.
 */
#include "web_ui.h"
#include "config.h"
#include "event_log.h"
#include "web_page.h"
#include "wifi_secrets.h"

#include <ESPmDNS.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>

namespace {

WebServer gServer(80);

constexpr uint32_t kStaRetryMs   = 30000;  // Re-try the router while on AP fallback.
constexpr uint32_t kApplyDelayMs = 500;    // Let the HTTP reply leave before switching.
constexpr const char* kNvsNamespace = "wifi";
constexpr size_t kMaxSsidLen = 32;         // 802.11 limits.
constexpr size_t kMinPassLen = 8;
constexpr size_t kMaxPassLen = 63;

const char* wifiModeName() {
    const bool ap  = (WiFi.getMode() & WIFI_MODE_AP) != 0;
    const bool sta = WiFi.status() == WL_CONNECTED;
    return ap && sta ? "AP+STA" : ap ? "AP" : "STA";
}

}  // namespace

void jsonString(String& out, const char* s) {
    out += '"';
    for (; s && *s; ++s) {
        const char c = *s;
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (static_cast<uint8_t>(c) < 0x20) {
                    char esc[8];
                    snprintf(esc, sizeof(esc), "\\u%04x", c);
                    out += esc;
                } else {
                    out += c;
                }
        }
    }
    out += '"';
}

void WebUi::begin(StateFn state, CommandFn command) {
    _state   = std::move(state);
    _command = std::move(command);

    WiFi.persistent(false);       // Credentials are kept in our own NVS namespace.
    WiFi.setHostname(cfg::WIFI_HOSTNAME);

    loadCredentials();
    registerRoutes();
}

void WebUi::start() {
    if (_running) return;
    _running = true;
    EventLog::add(EventSource::Sys, EventKind::Info, "Wi-Fi on");
    applyStation();
    gServer.begin();
}

void WebUi::stop() {
    if (!_running) return;
    gServer.stop();
    if (_mdnsUp) MDNS.end();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    _running      = false;
    _applyPending = false;
    _staOnline    = false;
    _apUp         = false;
    _mdnsUp       = false;
    EventLog::add(EventSource::Sys, EventKind::Info, "Wi-Fi off");
}

void WebUi::loadCredentials() {
    Preferences prefs;
    prefs.begin(kNvsNamespace, /*readOnly=*/false);
    if (prefs.isKey("ssid")) {
        _ssid = prefs.getString("ssid", "");
        _pass = prefs.getString("pass", "");
    } else {
        _ssid = secrets::WIFI_STA_SSID;  // Build-time default.
        _pass = secrets::WIFI_STA_PASSWORD;
    }
    prefs.end();
}

void WebUi::saveCredentials() const {
    Preferences prefs;
    prefs.begin(kNvsNamespace, /*readOnly=*/false);
    prefs.putString("ssid", _ssid);
    prefs.putString("pass", _pass);
    prefs.end();
}

void WebUi::applyStation() {
    _staConfigured = !_ssid.isEmpty();
    _staOnline     = false;
    if (WiFi.getMode() & WIFI_MODE_STA) WiFi.disconnect(false);

    if (!_staConfigured) {
        if (_apUp) WiFi.mode(WIFI_AP);  // Drop the station side.
        else       startAccessPoint();
        EventLog::add(EventSource::Sys, EventKind::Info, "Wi-Fi: no network configured, access point only");
        return;
    }
    // Keep the AP if it is already up: it is the way back if the new network fails.
    WiFi.mode(_apUp ? WIFI_AP_STA : WIFI_STA);
    WiFi.begin(_ssid.c_str(), _pass.c_str());
    _staStartMs = _staRetryMs = millis();
    EventLog::add(EventSource::Sys, EventKind::Info, "Wi-Fi: joining \"%s\"...", _ssid.c_str());
}

void WebUi::startAccessPoint() {
    // AP_STA keeps the station side alive so it can keep retrying the router.
    WiFi.mode(_staConfigured ? WIFI_AP_STA : WIFI_AP);
    WiFi.softAP(cfg::WIFI_AP_SSID, cfg::WIFI_AP_PASSWORD);
    _apUp = true;
    startMdns();
    EventLog::add(EventSource::Sys, EventKind::Info, "Wi-Fi AP \"%s\" (pass \"%s\"): http://%s/",
                  cfg::WIFI_AP_SSID, cfg::WIFI_AP_PASSWORD, WiFi.softAPIP().toString().c_str());
}

void WebUi::startMdns() {
    if (_mdnsUp) return;
    _mdnsUp = MDNS.begin(cfg::WIFI_HOSTNAME);
    if (_mdnsUp) MDNS.addService("http", "tcp", 80);
}

void WebUi::handleStation() {
    const bool connected = WiFi.status() == WL_CONNECTED;

    if (connected && !_staOnline) {
        _staOnline = true;
        startMdns();
        EventLog::add(EventSource::Sys, EventKind::Info,
                      "Wi-Fi STA \"%s\": http://%s/ (or http://%s.local/), RSSI %d dBm",
                      _ssid.c_str(), WiFi.localIP().toString().c_str(),
                      cfg::WIFI_HOSTNAME, WiFi.RSSI());
        return;
    }
    if (connected) return;

    if (_staOnline) {
        _staOnline = false;
        _staRetryMs = millis();
        EventLog::add(EventSource::Sys, EventKind::Error, "Wi-Fi STA lost, retrying...");
    }

    const uint32_t now = millis();
    if (!_apUp && now - _staStartMs > cfg::WIFI_STA_TIMEOUT_MS) {
        EventLog::add(EventSource::Sys, EventKind::Error,
                      "Wi-Fi: could not join \"%s\" yet; starting own AP, will keep retrying",
                      _ssid.c_str());
        startAccessPoint();
        _staRetryMs = now;
    } else if (_apUp && now - _staRetryMs > kStaRetryMs) {
        _staRetryMs = now;
        LOG("[wifi] retrying \"%s\"\n", _ssid.c_str());
        WiFi.disconnect(false);
        WiFi.begin(_ssid.c_str(), _pass.c_str());
    }
}

void WebUi::registerRoutes() {
    gServer.on("/", HTTP_GET, [] {
        gServer.send_P(200, "text/html; charset=utf-8", WEB_PAGE);
    });

    gServer.on("/api/state", HTTP_GET, [this] {
        const uint32_t since = gServer.hasArg("since") ? gServer.arg("since").toInt() : 0;
        // Prefer the router-side details once the station is connected.
        const bool ap = WiFi.status() != WL_CONNECTED;

        String json;
        json.reserve(4096);
        json += "{\"device\":";
        jsonString(json, cfg::BLE_DEVICE_NAME);
        json += ",\"uptime_ms\":";
        json += millis();

        json += ",\"wifi\":{\"mode\":";
        jsonString(json, wifiModeName());
        json += ",\"ssid\":";
        jsonString(json, ap ? cfg::WIFI_AP_SSID : _ssid.c_str());
        json += ",\"sta_ssid\":";  // Configured network (the password is never sent).
        jsonString(json, _ssid.c_str());
        json += ",\"ip\":";
        jsonString(json, (ap ? WiFi.softAPIP() : WiFi.localIP()).toString().c_str());
        json += ",\"rssi\":";
        json += ap ? 0 : WiFi.RSSI();
        json += "},";

        if (_state) _state(json);

        json += ",\"events\":[";
        bool first = true;
        EventLog::forEachSince(since, [&](const Event& e) {
            if (!first) json += ',';
            first = false;
            json += "{\"seq\":";   json += e.seq;
            json += ",\"ms\":";    json += e.ms;
            json += ",\"src\":";   jsonString(json, EventLog::sourceName(e.src));
            json += ",\"kind\":";  jsonString(json, EventLog::kindName(e.kind));
            json += ",\"text\":";  jsonString(json, e.text);
            json += '}';
        });
        json += "],\"last_seq\":";
        json += EventLog::lastSeq();
        json += '}';

        gServer.sendHeader("Cache-Control", "no-store");
        gServer.send(200, "application/json", json);
    });

    gServer.on("/api/cmd", HTTP_POST, [this] {
        String cmd = gServer.arg("cmd");
        cmd.trim();
        if (cmd.isEmpty() || cmd.length() > cfg::CMD_MAX_LEN) {
            gServer.send(400, "application/json", "{\"ok\":false,\"error\":\"cmd missing or too long\"}");
            return;
        }
        if (_command) _command(cmd.c_str());
        gServer.send(200, "application/json", "{\"ok\":true}");
    });

    gServer.on("/api/wifi", HTTP_POST, [this] {
        String ssid = gServer.arg("ssid");
        const String pass = gServer.arg("pass");
        ssid.trim();
        const char* error = nullptr;
        if (ssid.length() > kMaxSsidLen) {
            error = "SSID too long (max 32)";
        } else if (!pass.isEmpty() && (pass.length() < kMinPassLen || pass.length() > kMaxPassLen)) {
            error = "password must be empty (open network) or 8-63 characters";
        }
        if (error) {
            String body = "{\"ok\":false,\"error\":";
            jsonString(body, error);
            body += '}';
            gServer.send(400, "application/json", body);
            return;
        }
        _ssid = ssid;
        _pass = pass;
        saveCredentials();
        EventLog::add(EventSource::Web, EventKind::Action, "Wi-Fi network set to \"%s\" (saved to NVS)",
                      _ssid.c_str());
        // Reconnect from handle(), after this reply has been sent.
        _applyPending = true;
        _applyAtMs    = millis();
        gServer.send(200, "application/json", "{\"ok\":true}");
    });

    gServer.onNotFound([] { gServer.send(404, "text/plain", "not found"); });
}

void WebUi::handle() {
    if (!_running) return;
    if (_applyPending && millis() - _applyAtMs >= kApplyDelayMs) {
        _applyPending = false;
        applyStation();
    }
    if (_staConfigured) handleStation();
    gServer.handleClient();
}
