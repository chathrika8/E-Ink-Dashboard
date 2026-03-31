#pragma once
// =============================================================================
// InkPanel — WiFi Client
// Connects to stored SSID (via WiFiManager) with timeout and graceful failure.
// Provides connect/disconnect helpers that ensure BLE is stopped first.
// =============================================================================
#include <Arduino.h>
#include "../config.h"

class WiFiClient_ {
public:
    static WiFiClient_& instance();

    // Start WiFiManager captive portal on first boot (blocking until connected
    // or timeout). Returns true if credentials were saved.
    bool provision(uint32_t timeoutSec = WIFI_CAPTIVE_AP_TIMEOUT_S);

    // Connect to stored credentials (non-blocking with timeout).
    // Returns true if connected within WIFI_CONNECT_TIMEOUT_MS.
    bool connect();

    // Disconnect and turn off radio. Must be called before BLE starts.
    void disconnect();

    // True if currently associated
    bool isConnected() const;

    // Most recent connection RSSI (dBm)
    int rssi() const;

    // SSID of current/last connection
    const char* ssid() const;

private:
    WiFiClient_() = default;
};

inline WiFiClient_& WifiClient() { return WiFiClient_::instance(); }
