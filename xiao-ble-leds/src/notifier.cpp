/**
 * @file notifier.cpp
 * @brief ntfy.sh message queue and HTTPS delivery.
 */
#include "notifier.h"
#include "config.h"
#include "event_log.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>

void Notifier::send(const char* text) {
    if (_count == kQueueLen) dropFront();
    snprintf(_queue[_count++], kTextLen, "%s", text);

    if (cfg::WEB_UI_MODE == cfg::WebUiMode::Off) {
        EventLog::add(EventSource::Sys, EventKind::Error,
                      "notification \"%s\" cannot be sent: Wi-Fi is disabled (WEB_UI_MODE)", text);
    } else {
        EventLog::add(EventSource::Sys, EventKind::Info,
                      "notification queued (sent once Wi-Fi is connected): \"%s\"", text);
    }
}

void Notifier::handle() {
    if (_count == 0 || WiFi.status() != WL_CONNECTED) return;

    const uint32_t now = millis();
    if (_failedOnce && now - _lastTryMs < cfg::NOTIFY_RETRY_MS) return;
    _lastTryMs = now;

    // One message per call keeps each loop() iteration short.
    if (deliver(_queue[0])) {
        dropFront();
        _failedOnce = false;
    } else {
        _failedOnce = true;
    }
}

bool Notifier::deliver(const char* text) {
    NetworkClientSecure tls;
    tls.useBuiltinCACertBundle();

    HTTPClient http;
    http.setConnectTimeout(cfg::NOTIFY_TIMEOUT_MS);
    http.setTimeout(cfg::NOTIFY_TIMEOUT_MS);
    if (!http.begin(tls, cfg::NTFY_URL)) {
        EventLog::add(EventSource::Sys, EventKind::Error, "notification: bad URL %s", cfg::NTFY_URL);
        return false;
    }
    http.addHeader("Content-Type", "text/plain; charset=utf-8");
    const int code = http.POST(reinterpret_cast<uint8_t*>(const_cast<char*>(text)), strlen(text));
    http.end();

    if (code >= 200 && code < 300) {
        EventLog::add(EventSource::Sys, EventKind::Info, "notification sent: \"%s\"", text);
        return true;
    }
    EventLog::add(EventSource::Sys, EventKind::Error,
                  "notification failed (%d %s), retrying in %lu s", code,
                  code < 0 ? HTTPClient::errorToString(code).c_str() : "HTTP",
                  static_cast<unsigned long>(cfg::NOTIFY_RETRY_MS / 1000));
    return false;
}

void Notifier::dropFront() {
    if (_count == 0) return;
    for (size_t i = 1; i < _count; ++i) memcpy(_queue[i - 1], _queue[i], kTextLen);
    --_count;
}
