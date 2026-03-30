// =============================================================================
// InkPanel — BLE GATT Server Implementation (NimBLE-Arduino)
// =============================================================================
#include "ble_server.h"
#include "../config.h"
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <ArduinoJson.h>
#include <Preferences.h>

// ── Module-level statics ──────────────────────────────────────────────────────
static NimBLEServer*         s_server      = nullptr;
static NimBLECharacteristic* s_charConfig  = nullptr;
static NimBLECharacteristic* s_charNotif   = nullptr;
static NimBLECharacteristic* s_charStatus  = nullptr;

static volatile bool s_configUpdated = false;
static volatile bool s_notifUpdated  = false;
static char s_configBuf[512];
static char s_notifBuf[128];

// ── Callbacks ─────────────────────────────────────────────────────────────────

class ConfigWriteCallback : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* pChar, NimBLEConnInfo& info) override {
        std::string val = pChar->getValue();
        strncpy(s_configBuf, val.c_str(), sizeof(s_configBuf) - 1);
        s_configBuf[sizeof(s_configBuf) - 1] = '\0';
        s_configUpdated = true;
    }
};

class NotifWriteCallback : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* pChar, NimBLEConnInfo& info) override {
        std::string val = pChar->getValue();
        strncpy(s_notifBuf, val.c_str(), sizeof(s_notifBuf) - 1);
        s_notifBuf[sizeof(s_notifBuf) - 1] = '\0';
        s_notifUpdated = true;
    }
};

static ConfigWriteCallback s_configCb;
static NotifWriteCallback  s_notifCb;

// ── processConfig() — parse JSON config blob and persist to NVS ───────────────
static void processConfig(const char* json) {
    JsonDocument doc;
    if (deserializeJson(doc, json) != DeserializationError::Ok) return;

    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, false)) return;

    auto saveStr = [&](const char* key, const char* jsonKey) {
        if (doc[jsonKey].is<const char*>()) {
            const char* val = doc[jsonKey];
            if (val && val[0]) prefs.putString(key, val);
        }
    };

    saveStr(NVS_KEY_OWM_KEY,      "owm_key");
    saveStr(NVS_KEY_OWM_LAT,      "owm_lat");
    saveStr(NVS_KEY_OWM_LON,      "owm_lon");
    saveStr(NVS_KEY_OWM_UNITS,    "owm_units");
    saveStr(NVS_KEY_GCAL_ACCESS,  "gcal_access");
    saveStr(NVS_KEY_GCAL_REFRESH, "gcal_refresh");
    saveStr("gcal_client_id",     "gcal_client_id");
    saveStr("gcal_client_sec",    "gcal_client_sec");
    saveStr(NVS_KEY_SP_ACCESS,    "sp_access");
    saveStr(NVS_KEY_SP_REFRESH,   "sp_refresh");
    saveStr(NVS_KEY_SP_CLIENT,    "sp_client_id");
    saveStr(NVS_KEY_OTA_PASS,     "ota_pass");
    saveStr(NVS_KEY_NTP_SERVER,   "ntp_server");

    if (doc["tz_offset_s"].is<int>()) {
        prefs.putInt(NVS_KEY_TZ_OFFSET, (int32_t)doc["tz_offset_s"]);
    }

    prefs.end();
}

// ── processNotification() — parse "sender|message" and push to RTC buffer ────
static void processNotification(const char* raw, RtcState& state) {
    // Expected format: "SenderName|Message text"
    char sender[NOTIF_SENDER_LEN]  = "Unknown";
    char message[NOTIF_MAX_LEN]    = "";

    const char* pipe = strchr(raw, '|');
    if (pipe) {
        size_t senderLen = min((size_t)(pipe - raw), (size_t)(NOTIF_SENDER_LEN - 1));
        strncpy(sender, raw, senderLen);
        sender[senderLen] = '\0';
        strncpy(message, pipe + 1, sizeof(message) - 1);
    } else {
        strncpy(message, raw, sizeof(message) - 1);
    }

    rtc_push_notification(sender, message);
}

// ── build status JSON for STATUS_READ characteristic ─────────────────────────
static void buildStatusJson(const RtcState& state, char* buf, size_t len) {
    JsonDocument doc;
    doc["mode"]      = state.active_mode;
    doc["boot"]      = state.boot_count;
    doc["fw"]        = FW_VERSION_STR;
    doc["notif"]     = state.notif_count;
    doc["ntp_ok"]    = (state.ntp_epoch > 0);
    serializeJson(doc, buf, len);
}

// ── BleServer implementation ──────────────────────────────────────────────────
BleServer& BleServer::instance() {
    static BleServer inst;
    return inst;
}

void BleServer::start(RtcState& state) {
    if (_started) return;
    _state = &state;

    NimBLEDevice::init(BLE_DEVICE_NAME);
    NimBLEDevice::setPower(ESP_PWR_LVL_P3); // +3 dBm — conservative power

    s_server = NimBLEDevice::createServer();

    NimBLEService* svc = s_server->createService(BLE_SERVICE_UUID);

    // CONFIG_WRITE — write only
    s_charConfig = svc->createCharacteristic(
        BLE_CHAR_CONFIG_UUID,
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR
    );
    s_charConfig->setCallbacks(&s_configCb);

    // NOTIF_WRITE — write only
    s_charNotif = svc->createCharacteristic(
        BLE_CHAR_NOTIF_UUID,
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR
    );
    s_charNotif->setCallbacks(&s_notifCb);

    // STATUS_READ — read only, refreshed each poll
    s_charStatus = svc->createCharacteristic(
        BLE_CHAR_STATUS_UUID,
        NIMBLE_PROPERTY::READ
    );
    char statusBuf[256];
    buildStatusJson(state, statusBuf, sizeof(statusBuf));
    s_charStatus->setValue(statusBuf);

    svc->start();

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->addServiceUUID(BLE_SERVICE_UUID);
    adv->setScanResponse(true);
    adv->start(BLE_ADVERTISE_DURATION_S * 1000); // ms

    state.ble_config_active = true;
    _started = true;
}

void BleServer::stop() {
    if (!_started) return;

    NimBLEDevice::getAdvertising()->stop();
    NimBLEDevice::deinit(true); // true = clear all memory

    s_server     = nullptr;
    s_charConfig = nullptr;
    s_charNotif  = nullptr;
    s_charStatus = nullptr;

    if (_state) _state->ble_config_active = false;
    _started = false;
}

bool BleServer::poll(RtcState& state) {
    bool updated = false;

    if (s_configUpdated) {
        s_configUpdated = false;
        processConfig(s_configBuf);

        // Update RTC timezone offset if changed
        Preferences prefs;
        if (prefs.begin(NVS_NAMESPACE, true)) {
            state.utc_offset_s = prefs.getInt(NVS_KEY_TZ_OFFSET, 0);
            prefs.end();
        }

        // Refresh status characteristic
        if (s_charStatus) {
            char statusBuf[256];
            buildStatusJson(state, statusBuf, sizeof(statusBuf));
            s_charStatus->setValue(statusBuf);
        }
        updated = true;
    }

    if (s_notifUpdated) {
        s_notifUpdated = false;
        processNotification(s_notifBuf, state);
        updated = true;
    }

    return updated;
}

bool BleServer::isConnected() const {
    return s_server && s_server->getConnectedCount() > 0;
}

bool BleServer::isAdvertising() const {
    if (!_started) return false;
    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    return adv && adv->isAdvertising();
}
