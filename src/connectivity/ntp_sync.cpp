// =============================================================================
// InkPanel — NTP Sync Implementation
// =============================================================================
#include "ntp_sync.h"
#include "../config.h"
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <Preferences.h>
#include <Arduino.h>

int64_t NtpSync::syncTime(const char* serverOverride) {
    // Determine NTP server — use NVS value, then default
    char serverBuf[64] = NTP_SERVER_DEFAULT;
    if (!serverOverride) {
        Preferences prefs;
        if (prefs.begin(NVS_NAMESPACE, true)) {
            String stored = prefs.getString(NVS_KEY_NTP_SERVER, NTP_SERVER_DEFAULT);
            strncpy(serverBuf, stored.c_str(), sizeof(serverBuf) - 1);
            prefs.end();
        }
    } else {
        strncpy(serverBuf, serverOverride, sizeof(serverBuf) - 1);
    }

    WiFiUDP udp;
    NTPClient ntp(udp, serverBuf, 0 /*offset applied in firmware*/, NTP_TIMEOUT_MS);
    ntp.begin();

    // Attempt up to 3 updates
    bool ok = false;
    for (int attempt = 0; attempt < 3 && !ok; attempt++) {
        ok = ntp.update();
        if (!ok) delay(500);
    }

    ntp.end();
    udp.stop();

    if (!ok) return 0;

    return (int64_t)ntp.getEpochTime();
}
