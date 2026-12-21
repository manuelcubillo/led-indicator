/**
 * @file config.h
 * @brief Central place for every hardware pin, BLE identifier and tunable
 *        constant of the firmware. Change values here, not in the modules.
 */
#pragma once

#include <Arduino.h>

// -----------------------------------------------------------------------------
// Debug logging (enabled with -DAPP_DEBUG_LOG=1 in platformio.ini)
// -----------------------------------------------------------------------------
#if APP_DEBUG_LOG
  #define LOG(...)  Serial.printf(__VA_ARGS__)
#else
  #define LOG(...)  do {} while (0)
#endif

namespace cfg {

// -----------------------------------------------------------------------------
// Firmware version (shown on the web monitor and logged at boot).
// Bump both values on every release.
// -----------------------------------------------------------------------------
constexpr const char* FW_VERSION = "1.4.0";
constexpr const char* FW_DATE    = "2026-12-21";

// -----------------------------------------------------------------------------
// LED pins (XIAO silkscreen label -> ESP32-C6 GPIO)
//   D1 = GPIO1, D3 = GPIO21, D4 = GPIO22
// Each LED is wired: GPIO -> resistor -> LED anode, LED cathode -> GND.
// D2 is reserved for the power button (see below).
// -----------------------------------------------------------------------------
constexpr uint8_t PIN_LED_RED    = D1;
constexpr uint8_t PIN_LED_YELLOW = D4;
constexpr uint8_t PIN_LED_BLUE   = D3;

// PWM settings used for brightness control (LEDC peripheral). The LEDC is
// clocked from RC_FAST (~17.5 MHz) so it keeps running in light sleep: a steady
// LED needs no CPU at all. RC_FAST is not precise; irrelevant for an LED.
constexpr uint32_t PWM_FREQ_HZ  = 5000;  // Above flicker perception.
constexpr uint8_t  PWM_RES_BITS = 10;    // Duty range 0..1023.

// Blink period limits accepted from the client (milliseconds, full cycle).
constexpr uint32_t BLINK_MIN_MS = 50;
constexpr uint32_t BLINK_MAX_MS = 10000;

// -----------------------------------------------------------------------------
// Power button: push button between the pin and GND, internal pull-up.
// It must be an LP GPIO (GPIO0-7) to wake the ESP32-C6 from deep sleep; on the
// XIAO those are D0 (battery ADC), D1 (red LED) and D2 (this button).
//   long press  -> power off (deep sleep, wake-up only with the button)
//   short press -> wakes the board when it is asleep / reserved when awake
// -----------------------------------------------------------------------------
constexpr uint8_t  PIN_POWER_BUTTON      = D2;     // GPIO2
constexpr uint32_t BUTTON_DEBOUNCE_MS    = 30;     // Stable time to accept a change.
constexpr uint32_t BUTTON_LONG_PRESS_MS  = 2000;   // Hold time that powers off.
constexpr uint32_t POWER_OFF_FLASH_MS    = 300;    // All-LEDs flash confirming power-off.

// -----------------------------------------------------------------------------
// Battery measurement
// The XIAO ESP32-C6 has no internal battery divider, so an external one is
// required: BAT+ -> 220k -> A0 -> 220k -> GND (+100 nF from A0 to GND).
// -----------------------------------------------------------------------------
constexpr uint8_t  PIN_BATTERY_ADC     = A0;      // GPIO0
constexpr float    BATTERY_DIVIDER     = 2.0f;    // (R1 + R2) / R2
constexpr uint8_t  BATTERY_SAMPLES     = 16;      // Averaged ADC readings.
constexpr uint32_t BATTERY_PERIOD_MS   = 60000;   // Measure + notify period.

// Reading (after the divider) of a fully charged battery, measured on this
// board: 4040 mV. The ADC with this high-impedance divider reads low, so the
// LiPo curve of battery_monitor.cpp (written for a real 4.20 V) is scaled by
// BATTERY_FULL_MV / 4200: a 4040 mV reading is 100 %.
constexpr uint16_t BATTERY_FULL_MV     = 4040;

// Low battery: entered below LOW_PCT, left again at LOW_CLEAR_PCT (hysteresis,
// so a reading that wobbles around the threshold does not toggle it).
constexpr uint8_t  BATTERY_LOW_PCT       = 20;
constexpr uint8_t  BATTERY_LOW_CLEAR_PCT = 25;
// Charge complete: see CHARGE_FULL_* below.

// Low battery pattern, shown on the LED assigned to the "dnd" signal
// (yellow if dnd has no LED): BLINKS flashes of ON_MS with OFF_MS gaps,
// starting again every REPEAT_MS.
constexpr uint8_t  LOW_BAT_BLINKS       = 3;
constexpr uint32_t LOW_BAT_BLINK_ON_MS  = 1000;
constexpr uint32_t LOW_BAT_BLINK_OFF_MS = 1000;
constexpr uint32_t LOW_BAT_REPEAT_MS    = 30000;

// Charging indication (src/charge_monitor.*): the dnd LED (yellow if dnd has
// no LED) blinks with this full period while charging, until the charge is
// complete (CHARGE_FULL_*). It takes precedence over the low-battery pattern.
// The "charge completed" push notification is sent at that moment too.
// Charging = a USB host (PC) is attached, or the battery readings say so:
//   on  : step up >= STEP_MV between two readings, or rise >= RISE_MV across
//         the last WINDOW readings (one every BATTERY_PERIOD_MS);
//   off : reading DROP_MV below the highest one of the window (unplugged).
constexpr uint32_t CHARGE_BLINK_MS = 1000;   // 1 Hz.
// End of charge: the charger holds the cell at its final voltage (~4150 mV
// read here) while the current tapers off. "Full" = every reading of the
// last FULL_HOLD readings at or above FULL_MV - FULL_TOL_MV (ADC noise).
constexpr uint16_t CHARGE_FULL_MV          = 4150;
constexpr uint16_t CHARGE_FULL_TOL_MV      = 20;
constexpr uint8_t  CHARGE_FULL_HOLD        = 30;  // 30 min with 60 s readings.
constexpr uint16_t CHARGE_STEP_MV  = 20;
constexpr uint16_t CHARGE_RISE_MV  = 8;
constexpr size_t   CHARGE_WINDOW   = 15;     // 15 min with 60 s readings.
constexpr uint16_t CHARGE_DROP_MV  = 15;

// -----------------------------------------------------------------------------
// Push notifications (ntfy.sh): low battery and charge complete.
// Equivalent to: curl -d "<text>" ntfy.sh/<topic>. Needs the Wi-Fi station to
// be connected to a network with internet (not the board's own AP).
// Messages are kept and retried until they can be delivered.
// -----------------------------------------------------------------------------
constexpr const char* NTFY_URL          = "https://ntfy.sh/led-indicator-lowBatteryWarning";
constexpr uint32_t    NOTIFY_TIMEOUT_MS = 8000;    // Per HTTP request.
constexpr uint32_t    NOTIFY_RETRY_MS   = 60000;   // Between failed attempts.

// -----------------------------------------------------------------------------
// RF antenna switch (XIAO ESP32-C6 specific)
//   GPIO3  LOW  -> enables the RF switch
//   GPIO14 LOW  -> on-board ceramic antenna, HIGH -> external U.FL antenna
// -----------------------------------------------------------------------------
constexpr uint8_t PIN_RF_SWITCH_EN  = 3;
constexpr uint8_t PIN_RF_ANT_SELECT = 14;
constexpr bool    USE_EXTERNAL_ANTENNA = false;

// -----------------------------------------------------------------------------
// Feature switch: Wi-Fi + embedded web monitor (details further below).
// Wi-Fi costs ~35-80 mA extra, so by default it only runs while a PC is
// attached to the USB-C port (the board is then powered by USB):
//   Off     : never (no web page, no push notifications)
//   Always  : always on, also on battery
//   WhenUsb : on while a USB host is attached (see USB_GONE_MS)
// -----------------------------------------------------------------------------
enum class WebUiMode : uint8_t { Off, Always, WhenUsb };
constexpr WebUiMode WEB_UI_MODE      = WebUiMode::WhenUsb;
// The USB host is considered gone only after this long without seeing it:
// the SOF-based detection reports short false "disconnected" glitches.
// Used by the web switch and by the charging detection.
constexpr uint32_t  USB_GONE_MS      = 5000;

// -----------------------------------------------------------------------------
// BLE identity
// -----------------------------------------------------------------------------
constexpr const char* BLE_DEVICE_NAME = "led_indicator";

// Custom LED control service and its characteristics (random UUIDv4).
constexpr const char* UUID_LED_SERVICE  = "e3043156-aada-4147-8a92-5e029e581e06";
constexpr const char* UUID_CMD_CHAR     = "512dae39-4b3a-41d4-8493-01088e664d61"; // Write
constexpr const char* UUID_STATUS_CHAR  = "a381fdeb-f8a0-47a2-a166-ad0fc7311a78"; // Read/Notify

// Standard SIG Battery Service / Battery Level characteristic.
constexpr uint16_t UUID_BATTERY_SERVICE = 0x180F;
constexpr uint16_t UUID_BATTERY_LEVEL   = 0x2A19;

// Advertising interval in units of 0.625 ms. A slow interval saves battery
// at the cost of slightly longer discovery time (~0.5-1 s here).
// While Wi-Fi is on, the radio is time-shared (coexistence) and many slow
// advertisements are lost: discovery took 20-30 s. The board switches to the
// fast interval then; the extra cost is negligible next to Wi-Fi's.
constexpr uint16_t ADV_INTERVAL_MIN      = 800;   // 500 ms
constexpr uint16_t ADV_INTERVAL_MAX      = 1200;  // 750 ms
constexpr uint16_t ADV_FAST_INTERVAL_MIN = 160;   // 100 ms
constexpr uint16_t ADV_FAST_INTERVAL_MAX = 240;   // 150 ms

// TX power in dBm. 0 dBm is plenty for a desk/room; raise if range is short.
constexpr int8_t BLE_TX_POWER_DBM = 0;

// Max length of one text command and depth of the command queue.
constexpr size_t CMD_MAX_LEN     = 64;
constexpr size_t CMD_QUEUE_DEPTH = 8;

// -----------------------------------------------------------------------------
// Wi-Fi + embedded web monitor
// The network to join is edited from the web page and stored in NVS; until it
// is set there, WIFI_STA_SSID (include/wifi_secrets.h) is used. If the SSID is
// empty or the connection fails, the board creates its own access point.
// The monitor page is served on port 80 in both cases.
// When it runs is decided by WEB_UI_MODE (above).
// -----------------------------------------------------------------------------
constexpr const char* WIFI_HOSTNAME        = "led-indicator";   // led-indicator.local
constexpr const char* WIFI_AP_SSID         = "led_indicator";
constexpr const char* WIFI_AP_PASSWORD     = "ledindicator";    // >= 8 chars
constexpr uint32_t    WIFI_STA_TIMEOUT_MS  = 12000;

// Entries kept in the in-RAM event log shown on the web page.
constexpr size_t EVENT_LOG_SIZE     = 60;
constexpr size_t EVENT_TEXT_LEN     = 80;

// -----------------------------------------------------------------------------
// Sleep scheduler
// -----------------------------------------------------------------------------
constexpr uint32_t SCHEDULE_CHECK_MS   = 30000; // How often the window is checked.
constexpr uint32_t SLEEP_NOTICE_MS     = 300;   // Time to flush the "SLEEP"/"OFF" notify.
// Any epoch below this is treated as "clock not set" (2024-01-01 00:00 UTC).
constexpr time_t   MIN_VALID_EPOCH     = 1704067200;

// -----------------------------------------------------------------------------
// Power management (src/power_manager.*)
// The CPU runs at CPU_FREQ_MHZ while working and drops to CPU_MIN_FREQ_MHZ
// (crystal) when only waiting. With LIGHT_SLEEP_ENABLED the chip sleeps
// whenever every task is blocked; BLE wakes it for each radio event, the
// button by GPIO, timers by RTC. Needs the custom_sdkconfig of platformio.ini.
// No light sleep while a USB host is attached (logs and flashing keep working).
// -----------------------------------------------------------------------------
constexpr uint32_t CPU_FREQ_MHZ        = 80;  // Minimum that keeps the radio running.
constexpr uint32_t CPU_MIN_FREQ_MHZ    = 40;  // XTAL frequency of the ESP32-C6.
constexpr bool     LIGHT_SLEEP_ENABLED = true;

// Longest time loop() stays blocked when nothing is pending. Commands and the
// button wake it at once; LED blinks and the low-battery pattern wake it
// exactly when the next change is due. This only bounds the latency of the
// slow checks (signal timeouts, battery, schedule).
constexpr uint32_t IDLE_TICK_MS   = 1000;
constexpr uint32_t BUTTON_POLL_MS = 10;   // While the button is held / bouncing.
constexpr uint32_t WEB_POLL_MS    = 20;   // HTTP server polling when Wi-Fi is on.

}  // namespace cfg
