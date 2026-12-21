/**
 * @file ble_link.h
 * @brief BLE peripheral (GATT server) exposing:
 *
 *   LED service (custom 128-bit UUID)
 *     - CMD    : Write / WriteNoResponse  -> text command from the PC
 *     - STATUS : Read / Notify            -> text replies ("OK ...", "ERR ...")
 *   Battery service (0x180F, standard)
 *     - Battery Level (0x2A19): Read / Notify, uint8 0..100
 *
 * Writes arrive in the NimBLE host task. They are copied into a FreeRTOS
 * queue and consumed from loop(), so hardware is only touched from one task.
 * Each write also wakes loop(), which may be blocked (light sleep) until its
 * next deadline.
 */
#pragma once

#include <Arduino.h>

class BleLink {
public:
    /** Initialise the stack, build the GATT table and start advertising. */
    void begin();

    /** Pop the next pending command. Returns false if the queue is empty. */
    bool popCommand(char* out, size_t outLen);

    /** Send one text line to the client (notify) and cache it for reads. */
    void sendStatus(const char* line);

    /**
     * Fast advertising interval (while Wi-Fi is on, to survive coexistence)
     * or the slow, low-power one. Applied at once if advertising.
     */
    void setFastAdvertising(bool fast);

    /** Update the Battery Level characteristic and notify subscribers. */
    void setBatteryLevel(uint8_t percent);

    bool isConnected() const;

    /** Copy the connected client's address ("" when none) into out. */
    void peerAddress(char* out, size_t len) const;

    /** Called from the NimBLE host task; public only so callbacks can reach it. */
    void enqueueFromBleTask(const uint8_t* data, size_t len);
};
