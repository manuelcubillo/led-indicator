/**
 * @file wifi_secrets.example.h
 * @brief Template for wifi_secrets.h. Copy it to include/wifi_secrets.h and
 *        fill in your network. wifi_secrets.h is git-ignored.
 *
 * Leave WIFI_STA_SSID empty to make the board create its own access point
 * ("led_indicator", see config.h).
 */
#pragma once

namespace secrets {
constexpr const char* WIFI_STA_SSID     = "";
constexpr const char* WIFI_STA_PASSWORD = "";
}  // namespace secrets
