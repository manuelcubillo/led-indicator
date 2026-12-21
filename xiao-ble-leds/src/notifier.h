/**
 * @file notifier.h
 * @brief Push notifications through ntfy.sh (HTTPS POST, text body):
 *        the equivalent of `curl -d "<text>" ntfy.sh/<topic>`.
 *
 * send() only queues the message; handle(), called from loop(), delivers it
 * once the Wi-Fi station is connected, retrying every cfg::NOTIFY_RETRY_MS on
 * failure. The request blocks loop() for its duration (a TLS handshake takes
 * about one second), which is acceptable for these rare events.
 * The server certificate is validated with the built-in Mozilla CA bundle.
 */
#pragma once

#include <Arduino.h>

class Notifier {
public:
    /** Queue one message. When the queue is full the oldest one is dropped. */
    void send(const char* text);

    /** Deliver pending messages when possible. Call from loop(). */
    void handle();

    size_t pending() const { return _count; }

private:
    static constexpr size_t kQueueLen = 4;
    static constexpr size_t kTextLen  = 96;

    bool deliver(const char* text);
    void dropFront();

    char     _queue[kQueueLen][kTextLen] = {};
    size_t   _count       = 0;
    bool     _failedOnce  = false;  // Wait NOTIFY_RETRY_MS before retrying.
    uint32_t _lastTryMs   = 0;
};
