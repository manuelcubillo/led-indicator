/**
 * @file ble_link.cpp
 * @brief NimBLE-Arduino 2.x implementation of the BLE GATT server.
 */
#include "ble_link.h"
#include "config.h"
#include "event_log.h"
#include "power_manager.h"

#include <NimBLEDevice.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

namespace {

/** Fixed-size queue item: one NUL-terminated command line. */
struct CmdMsg {
    char text[cfg::CMD_MAX_LEN + 1];
};

// Module-private state (single BLE link per firmware).
QueueHandle_t         gQueue       = nullptr;
NimBLEServer*         gServer      = nullptr;
NimBLECharacteristic* gStatusChar  = nullptr;
NimBLECharacteristic* gBatteryChar = nullptr;
BleLink*              gOwner       = nullptr;

// Address of the connected client. Written by the NimBLE task, read by loop().
char         gPeer[24] = "";
portMUX_TYPE gPeerMux  = portMUX_INITIALIZER_UNLOCKED;

void setPeer(const char* addr) {
    portENTER_CRITICAL(&gPeerMux);
    strncpy(gPeer, addr, sizeof(gPeer) - 1);
    gPeer[sizeof(gPeer) - 1] = '\0';
    portEXIT_CRITICAL(&gPeerMux);
}

#if CONFIG_BT_NIMBLE_EXT_ADV
constexpr uint8_t kAdvInstance = 0;  // Extended-advertising instance ID.
#endif

// -----------------------------------------------------------------------------
// Advertising
// The Arduino-ESP32 libs for the C6 build NimBLE with Bluetooth 5 extended
// advertising enabled, which replaces the legacy NimBLEAdvertising class.
// We still emit *legacy* PDUs so every PC / browser can discover the board.
// -----------------------------------------------------------------------------

/** Configure (first call) and start advertising. */
void startAdvertising() {
#if CONFIG_BT_NIMBLE_EXT_ADV
    static bool configured = false;
    NimBLEExtAdvertising* adv = NimBLEDevice::getAdvertising();
    if (!configured) {
        // Advertising packet: flags + 128-bit service UUID (21 of 31 bytes).
        NimBLEExtAdvertisement data(BLE_HCI_LE_PHY_1M, BLE_HCI_LE_PHY_1M);
        data.setLegacyAdvertising(true);
        data.setConnectable(true);
        data.setScannable(true);
        data.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
        data.addServiceUUID(cfg::UUID_LED_SERVICE);
        data.setMinInterval(cfg::ADV_INTERVAL_MIN);
        data.setMaxInterval(cfg::ADV_INTERVAL_MAX);

        // Scan response: the device name.
        NimBLEExtAdvertisement scanRsp(BLE_HCI_LE_PHY_1M, BLE_HCI_LE_PHY_1M);
        scanRsp.setLegacyAdvertising(true);
        scanRsp.setConnectable(true);
        scanRsp.setScannable(true);
        scanRsp.setName(cfg::BLE_DEVICE_NAME);

        configured = adv->setInstanceData(kAdvInstance, data) &&
                     adv->setScanResponseData(kAdvInstance, scanRsp);
        if (!configured) LOG("[ble] Failed to configure advertising data\n");
    }
    adv->start(kAdvInstance);
#else
    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->setName(cfg::BLE_DEVICE_NAME);
    adv->addServiceUUID(cfg::UUID_LED_SERVICE);  // Lets clients filter scans.
    adv->enableScanResponse(true);               // Name goes in scan response.
    adv->setMinInterval(cfg::ADV_INTERVAL_MIN);
    adv->setMaxInterval(cfg::ADV_INTERVAL_MAX);
    adv->start();
#endif
}

// -----------------------------------------------------------------------------
// Server callbacks: connection lifecycle.
// -----------------------------------------------------------------------------
class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* server, NimBLEConnInfo& info) override {
        setPeer(info.getAddress().toString().c_str());
        EventLog::add(EventSource::Ble, EventKind::Info, "client connected: %s",
                      info.getAddress().toString().c_str());
        // Ask the central for a relaxed connection interval (30-60 ms) with
        // some slave latency: plenty for LED commands and saves power.
        // Units: interval 1.25 ms, timeout 10 ms.
        server->updateConnParams(info.getConnHandle(), 24, 48, 4, 400);
    }

    void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int reason) override {
        setPeer("");
        EventLog::add(EventSource::Ble, EventKind::Info,
                      "client disconnected (reason 0x%02x), advertising again", reason);
        startAdvertising();
    }
};

// -----------------------------------------------------------------------------
// Command characteristic callbacks: forward writes to the queue.
// -----------------------------------------------------------------------------
class CmdCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* chr, NimBLEConnInfo&) override {
        const NimBLEAttValue value = chr->getValue();
        if (gOwner) gOwner->enqueueFromBleTask(value.data(), value.length());
    }
};

// -----------------------------------------------------------------------------
// Status characteristic callbacks: log when a client enables notifications.
// -----------------------------------------------------------------------------
class StatusCallbacks : public NimBLECharacteristicCallbacks {
    void onSubscribe(NimBLECharacteristic*, NimBLEConnInfo&, uint16_t subValue) override {
        EventLog::add(EventSource::Ble, EventKind::Info, "STATUS notifications %s",
                      subValue ? "enabled" : "disabled");
    }
};

ServerCallbacks gServerCallbacks;
CmdCallbacks    gCmdCallbacks;
StatusCallbacks gStatusCallbacks;

}  // namespace

void BleLink::begin() {
    gOwner = this;
    gQueue = xQueueCreate(cfg::CMD_QUEUE_DEPTH, sizeof(CmdMsg));

    NimBLEDevice::init(cfg::BLE_DEVICE_NAME);
    NimBLEDevice::setPower(cfg::BLE_TX_POWER_DBM);
    NimBLEDevice::setMTU(185);  // Room for long status lines.

    gServer = NimBLEDevice::createServer();
    gServer->setCallbacks(&gServerCallbacks);

    // --- LED control service ------------------------------------------------
    NimBLEService* ledSvc = gServer->createService(cfg::UUID_LED_SERVICE);

    NimBLECharacteristic* cmdChar = ledSvc->createCharacteristic(
        cfg::UUID_CMD_CHAR, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR,
        cfg::CMD_MAX_LEN);
    cmdChar->setCallbacks(&gCmdCallbacks);

    gStatusChar = ledSvc->createCharacteristic(
        cfg::UUID_STATUS_CHAR, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
    gStatusChar->setValue("READY");
    gStatusChar->setCallbacks(&gStatusCallbacks);

    // --- Standard battery service -------------------------------------------
    NimBLEService* batSvc = gServer->createService(NimBLEUUID(cfg::UUID_BATTERY_SERVICE));
    gBatteryChar = batSvc->createCharacteristic(
        NimBLEUUID(cfg::UUID_BATTERY_LEVEL), NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
    const uint8_t initial = 0;
    gBatteryChar->setValue(&initial, 1);


    // --- Advertising --------------------------------------------------------
    // Restarting is handled explicitly in onDisconnect().
    gServer->advertiseOnDisconnect(false);
    startAdvertising();

    EventLog::add(EventSource::Ble, EventKind::Info, "advertising as \"%s\" (%s)",
                  cfg::BLE_DEVICE_NAME, NimBLEDevice::getAddress().toString().c_str());
}

void BleLink::enqueueFromBleTask(const uint8_t* data, size_t len) {
    if (!gQueue || !data || len == 0) return;

    CmdMsg msg{};
    const size_t n = min(len, cfg::CMD_MAX_LEN);
    memcpy(msg.text, data, n);
    msg.text[n] = '\0';

    // Runs in the NimBLE task (not a hardware ISR): a 0-tick send is enough.
    // If the queue is full the command is dropped rather than blocking BLE.
    if (xQueueSend(gQueue, &msg, 0) != pdTRUE) {
        EventLog::add(EventSource::Ble, EventKind::Error, "queue full, dropped: %s", msg.text);
    }
    PowerManager::wakeLoop();  // loop() may be blocked until its next deadline.
}

bool BleLink::popCommand(char* out, size_t outLen) {
    if (!gQueue || !out || outLen == 0) return false;

    CmdMsg msg;
    if (xQueueReceive(gQueue, &msg, 0) != pdTRUE) return false;

    strncpy(out, msg.text, outLen - 1);
    out[outLen - 1] = '\0';
    return true;
}

void BleLink::sendStatus(const char* line) {
    if (!gStatusChar || !line) return;
    const size_t len = strlen(line);
    gStatusChar->setValue(reinterpret_cast<const uint8_t*>(line), len);  // For reads.
    if (isConnected()) {
        // Notify with an explicit payload so back-to-back lines are not merged.
        gStatusChar->notify(reinterpret_cast<const uint8_t*>(line), len);
    }
}

void BleLink::setBatteryLevel(uint8_t percent) {
    if (!gBatteryChar) return;
    gBatteryChar->setValue(&percent, 1);
    if (isConnected()) gBatteryChar->notify();
}

bool BleLink::isConnected() const {
    return gServer && gServer->getConnectedCount() > 0;
}

void BleLink::peerAddress(char* out, size_t len) const {
    if (!out || len == 0) return;
    portENTER_CRITICAL(&gPeerMux);
    strncpy(out, gPeer, len - 1);
    out[len - 1] = '\0';
    portEXIT_CRITICAL(&gPeerMux);
}
