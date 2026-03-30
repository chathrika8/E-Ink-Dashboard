// =============================================================================
// InkPanel — Mode 6: System Status
// Battery, WiFi SSID/RSSI, BLE status, firmware version, uptime, sync times.
// =============================================================================
#include "mode_system.h"
#include "../display/display_manager.h"
#include <Arduino.h>
#include <WiFi.h>
#include <LittleFS.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSans9pt7b.h>

// LiPo/Li-ion discharge curve reference points (mV → %)
static const uint32_t BAT_MV_FULL  = 4200;
static const uint32_t BAT_MV_EMPTY = 3300;

uint32_t ModeSystem::readBatteryMv() {
#if BATTERY_ADC_PIN >= 0
    // Assuming a 1:2 voltage divider (100kΩ / 100kΩ) with 3.3V ADC reference
    // ADC: 12-bit, 0–4095 = 0–3300 mV
    // Actual battery voltage = ADC reading × 2
    uint32_t raw = analogRead(BATTERY_ADC_PIN);
    uint32_t adcMv = (raw * 3300UL) / 4095UL;
    return adcMv * 2; // Divider factor
#else
    return 0; // Not configured
#endif
}

uint8_t ModeSystem::batteryPercent(uint32_t mv) {
    if (mv == 0) return 0;
    if (mv >= BAT_MV_FULL)  return 100;
    if (mv <= BAT_MV_EMPTY) return 0;
    return (uint8_t)((mv - BAT_MV_EMPTY) * 100UL / (BAT_MV_FULL - BAT_MV_EMPTY));
}

// ── render() ──────────────────────────────────────────────────────────────────
void ModeSystem::render(RtcState& state) {
    auto& D = Display();
    D.clearBuffer();
    D.drawStatusBar();

    int16_t x = 4;
    int16_t y = ZONE_CONTENT_Y0 + 12;
    const int16_t ROW_H = 13;

    auto printRow = [&](const char* label, const char* value) {
        D.raw().setFont(&FreeSansBold9pt7b);
        D.raw().setTextColor(GxEPD_BLACK);
        D.raw().setCursor(x, y);
        D.raw().print(label);

        D.raw().setFont(&FreeSans9pt7b);
        int16_t tx, ty; uint16_t tw, th;
        D.raw().getTextBounds(label, 0, 0, &tx, &ty, &tw, &th);
        D.raw().setCursor(x + tw + 4, y);
        D.raw().print(value);

        y += ROW_H;
    };

    // AHT10 local sensor
    char sensorBuf[40];
    if (state.sensor.valid) {
        snprintf(sensorBuf, sizeof(sensorBuf), "%d.%02d\xB0""C  %d.%02d%%RH",
                 state.sensor.temp_c_x100 / 100,
                 abs(state.sensor.temp_c_x100 % 100),
                 state.sensor.humidity_x100 / 100,
                 state.sensor.humidity_x100 % 100);
    } else {
        strncpy(sensorBuf, "Not detected", sizeof(sensorBuf) - 1);
    }
    printRow("AHT10:", sensorBuf);

    // Battery
    uint32_t batMv = readBatteryMv();
    char batBuf[24];
    if (batMv > 0) {
        uint8_t pct = batteryPercent(batMv);
        snprintf(batBuf, sizeof(batBuf), "%u mV  (%u%%)", batMv, pct);
    } else {
        strncpy(batBuf, "N/A (ADC not configured)", sizeof(batBuf) - 1);
    }
    printRow("Bat:", batBuf);

    // WiFi
    char wifiBuf[48];
    if (WiFi.isConnected()) {
        snprintf(wifiBuf, sizeof(wifiBuf), "%s  %d dBm",
                 WiFi.SSID().c_str(), WiFi.RSSI());
    } else {
        strncpy(wifiBuf, "Not connected", sizeof(wifiBuf) - 1);
    }
    printRow("WiFi:", wifiBuf);

    // BLE
    printRow("BLE:", state.ble_config_active ? "Active" : "Standby");

    // Firmware version
    char fwBuf[16];
    snprintf(fwBuf, sizeof(fwBuf), "v%s", FW_VERSION_STR);
    printRow("FW:", fwBuf);

    // Uptime
    char uptimeBuf[24];
    uint32_t upS = millis() / 1000;
    snprintf(uptimeBuf, sizeof(uptimeBuf), "%uh %um  #%lu boots",
             upS / 3600, (upS % 3600) / 60, (unsigned long)state.boot_count);
    printRow("Up:", uptimeBuf);

    // LittleFS free space
    char fsBuf[24];
    if (LittleFS.begin(false)) {
        uint32_t total = LittleFS.totalBytes();
        uint32_t used  = LittleFS.usedBytes();
        snprintf(fsBuf, sizeof(fsBuf), "%u KB free", (total - used) / 1024);
        LittleFS.end();
    } else {
        strncpy(fsBuf, "FS error", sizeof(fsBuf) - 1);
    }
    printRow("FS:", fsBuf);

    // Last sync times (compact)
    y += 2;
    D.drawDivider(y);
    y += 4;
    D.raw().setFont(nullptr);
    D.raw().setTextColor(GxEPD_BLACK);
    D.raw().setCursor(x, y + 6);

    auto syncAge = [](uint32_t t) -> uint32_t {
        uint32_t now = (uint32_t)rtc_current_epoch();
        return now > t ? (now - t) / 60 : 0;
    };

    char syncBuf[48];
    snprintf(syncBuf, sizeof(syncBuf),
             "NTP:%um  W:%um  Cal:%um  Sp:%um",
             syncAge(state.last_sync.clock),
             syncAge(state.last_sync.weather),
             syncAge(state.last_sync.calendar),
             syncAge(state.last_sync.spotify));
    D.raw().print(syncBuf);

    D.drawFooter(name(), FW_VERSION_STR);
}

// ── fetchData() ───────────────────────────────────────────────────────────────
void ModeSystem::fetchData(RtcState& state) {
    state.last_sync.system = (uint32_t)rtc_current_epoch();
}

// ── isRefreshDue() ────────────────────────────────────────────────────────────
bool ModeSystem::isRefreshDue(const RtcState& state) const {
    return true; // Always re-read local state
}

// ── sleepIntervalSeconds() ────────────────────────────────────────────────────
uint32_t ModeSystem::sleepIntervalSeconds(const RtcState& state) const {
    return SLEEP_INTERVAL_SYSTEM_S;
}
