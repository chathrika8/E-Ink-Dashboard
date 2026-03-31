// =============================================================================
// InkPanel — WiFi Client Implementation
// =============================================================================
#include <Arduino.h>
#include "wifi_client.h"
#include "../config.h"
#include <WiFiManager.h>
#include <WiFi.h>

WiFiClient_& WiFiClient_::instance() {
    static WiFiClient_ inst;
    return inst;
}

bool WiFiClient_::provision(uint32_t timeoutSec) {
    WiFiManager wm;
    wm.setConfigPortalTimeout(timeoutSec);
    wm.setConnectTimeout(30);
    wm.setDebugOutput(false);

    // Custom portal page title
    wm.setTitle("InkPanel Setup");

    bool result = wm.startConfigPortal("InkPanel-Setup");
    return result;
}

bool WiFiClient_::connect() {
    if (WiFi.isConnected()) return true;

    WiFi.mode(WIFI_STA);
    WiFi.begin(); // Uses stored credentials from NVS

    uint32_t start = millis();
    while (!WiFi.isConnected() && (millis() - start) < WIFI_CONNECT_TIMEOUT_MS) {
        delay(100);
    }

    return WiFi.isConnected();
}

void WiFiClient_::disconnect() {
    WiFi.disconnect(true, false); // disconnect, don't erase credentials
    WiFi.mode(WIFI_OFF);
    // Small delay to let radio power down cleanly
    delay(50);
}

bool WiFiClient_::isConnected() const {
    return WiFi.isConnected();
}

int WiFiClient_::rssi() const {
    return WiFi.RSSI();
}

const char* WiFiClient_::ssid() const {
    return WiFi.SSID().c_str();
}
