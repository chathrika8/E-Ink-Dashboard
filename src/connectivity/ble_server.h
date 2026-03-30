#pragma once
// =============================================================================
// InkPanel — BLE GATT Server (NimBLE)
// Three characteristics:
//   CONFIG_WRITE  — receive JSON config blob (API keys, location, timezone)
//   NOTIF_WRITE   — receive notification string from phone
//   STATUS_READ   — expose device status JSON
//
// CRITICAL: WiFi must be fully off before starting BLE. Never enable both.
// =============================================================================
#include "../rtc_state.h"

class BleServer {
public:
    static BleServer& instance();

    // Start BLE advertising. Auto-stops after BLE_ADVERTISE_DURATION_S seconds.
    // Call only after WiFi is disconnected.
    void start(RtcState& state);

    // Stop BLE and free resources. Call before starting WiFi.
    void stop();

    // Poll for incoming writes. Returns true if config was updated.
    // Call periodically while BLE is active.
    bool poll(RtcState& state);

    // True if a client is currently connected
    bool isConnected() const;

    // True if advertising is active
    bool isAdvertising() const;

private:
    BleServer() = default;
    BleServer(const BleServer&) = delete;

    RtcState*   _state = nullptr;
    bool        _started = false;
    bool        _configReceived = false;
    bool        _notifReceived = false;
};

inline BleServer& BLE() { return BleServer::instance(); }
