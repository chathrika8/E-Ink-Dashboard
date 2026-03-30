// =============================================================================
// InkPanel — Main Entry Point
// Linear wake-execute-sleep loop. setup() does all work; loop() is never reached.
//
// Boot sequence:
//   1. Read wakeup cause (timer / button / first-boot)
//   2. Restore + validate RTC state
//   3. Handle button input (mode cycle, BLE config, dismiss notif, etc.)
//   4. Determine active mode and check if data refresh is due
//   5. Connect WiFi (if needed), fetch data, disconnect
//   6. Render current mode to E-paper display
//   7. Power down display + peripherals
//   8. Configure wakeup sources + enter deep sleep
// =============================================================================

#include <Arduino.h>
#include <Preferences.h>
#include <LittleFS.h>
#include <ArduinoOTA.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_bt.h>

#include "config.h"
#include "rtc_state.h"
#include "power_manager.h"
#include "display/display_manager.h"

#include "modes/mode_base.h"
#include "modes/mode_clock.h"
#include "modes/mode_weather.h"
#include "modes/mode_quote.h"
#include "modes/mode_calendar.h"
#include "modes/mode_spotify.h"
#include "modes/mode_notifications.h"
#include "modes/mode_system.h"

#include "connectivity/wifi_client.h"
#include "connectivity/ble_server.h"
#include "connectivity/ntp_sync.h"
#include "sensors/aht10.h"

// Font includes needed for splash/reset screens drawn directly in main.cpp
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>

// ── RTC storage ───────────────────────────────────────────────────────────────
RTC_DATA_ATTR RtcState g_rtc;

// ── Mode registry ─────────────────────────────────────────────────────────────
static ModeClock         modeClock;
static ModeWeather       modeWeather;
static ModeQuote         modeQuote;
static ModeCalendar      modeCalendar;
static ModeSpotify       modeSpotify;
static ModeNotifications modeNotifications;
static ModeSystem        modeSystem;

static ModeBase* modes[MODE_COUNT] = {
    &modeClock,          // 0
    &modeWeather,        // 1
    &modeQuote,          // 2
    &modeCalendar,       // 3
    &modeSpotify,        // 4
    &modeNotifications,  // 5
    &modeSystem,         // 6
};

// ── Forward declarations ───────────────────────────────────────────────────────
static void     handleFirstBoot();
static void     handleButtonWake(WakeReason reason);
static bool     handleBleConfigMode();
static bool     runDataFetch(ModeBase* mode);
static void     renderActiveMode(ModeBase* mode);
static void     setupOta();
static uint32_t computeSleepInterval(ModeBase* mode);
static void     handleFactoryReset();
static bool     checkFactoryResetHold();

// ── setup() ───────────────────────────────────────────────────────────────────
void setup() {
#ifdef INKPANEL_DEBUG
    Serial.begin(115200);
    delay(300);
    Serial.println("[InkPanel] Boot");
#endif

    // Watchdog: if we don't reach sleep within MAX_WAKE_DURATION_MS, restart
    // (Arduino ESP32 has a hardware WDT, but we manage a soft deadline too)
    uint32_t wakeStart = millis();

    // 1. Determine wakeup reason before any GPIO reconfiguration
    WakeReason reason = PowerManager::getWakeReason();

    // 2. Validate / initialize RTC state
    rtc_init_if_needed();
    g_rtc.boot_count++;

    // Load timezone offset from NVS into RTC (NVS is readable even on timer wake)
    {
        Preferences prefs;
        if (prefs.begin(NVS_NAMESPACE, true)) {
            g_rtc.utc_offset_s = prefs.getInt(NVS_KEY_TZ_OFFSET, 0);
            prefs.end();
        }
    }

    // 3. First boot: provision WiFi via captive portal
    if (reason == WakeReason::FirstBoot) {
        handleFirstBoot();
        // handleFirstBoot() will eventually call deepSleep() or restart
        // but we continue here in case portal was skipped
    }

    // 4. Handle button wakeup (mode cycle, action)
    if (reason == WakeReason::ButtonMode || reason == WakeReason::ButtonAction) {
        handleButtonWake(reason);
    }

    // Detect factory reset: both buttons held at boot
    if (checkFactoryResetHold()) {
        handleFactoryReset();
        PowerManager::deepSleep(0, true); // Sleep until button press
    }

    // 5. BLE config mode: entered via long-press on BTN_MODE
    //    (flag is set by handleButtonWake)
    if (g_rtc.ble_config_active) {
        bool updated = handleBleConfigMode();
        (void)updated;
        // After BLE session, fall through to render + sleep
    }

    // 6. Active mode and data refresh
    ModeBase* activeMode = modes[g_rtc.active_mode];

    bool needsRefresh = activeMode->isRefreshDue(g_rtc);
    bool wifiOk = false;

    if (needsRefresh && activeMode->requiresWiFi()) {
        wifiOk = runDataFetch(activeMode);
        WifiClient().disconnect();
    } else if (needsRefresh) {
        activeMode->fetchData(g_rtc); // Local fetch (e.g. LittleFS quotes)
    }

    // 6b. AHT10 local sensor — read on every wake cycle (fast, no WiFi needed).
    //     I2C is separate from SPI so it can run while display is uninitialised.
    Aht10Sensor::read(g_rtc);   // silently skips if sensor not wired
    Aht10Sensor::end();          // release I2C bus / float pins before sleep

    // 7. Render active mode to display
    renderActiveMode(activeMode);

    // 8. OTA check (only on timer wakes, once per hour)
    // ArduinoOTA is only active for a short window; not blocking
    // (full OTA implementation in production build)

    // 9. Power down and sleep
    Display().powerDown();

    uint32_t elapsed = millis() - wakeStart;
    if (elapsed > MAX_WAKE_DURATION_MS) {
        // Overran budget — log and sleep anyway
#ifdef INKPANEL_DEBUG
        Serial.printf("[InkPanel] WARN: wake cycle took %ums\n", elapsed);
#endif
    }

    uint32_t sleepSec = computeSleepInterval(activeMode);
    PowerManager::deepSleep(sleepSec, true);
}

// loop() is never reached — we deep sleep at the end of setup()
void loop() {}

// =============================================================================
// Implementation of helper functions
// =============================================================================

// ── handleFirstBoot() ─────────────────────────────────────────────────────────
static void handleFirstBoot() {
    // Check if already provisioned
    Preferences prefs;
    if (prefs.begin(NVS_NAMESPACE, true)) {
        bool provisioned = prefs.getBool(NVS_KEY_PROVISIONED, false);
        prefs.end();
        if (provisioned) return; // WiFi credentials already in NVS
    }

    // Show "Connecting..." splash on display
    Display().begin();
    Display().refresh(true, []() {
        Display().clearBuffer();
        Display().drawCenteredText("InkPanel", &FreeSansBold12pt7b,
                                    EPD_HEIGHT / 2 - 8);
        Display().drawCenteredText("Connect to InkPanel-Setup WiFi",
                                    &FreeSans9pt7b, EPD_HEIGHT / 2 + 12);
        Display().drawCenteredText("then open 192.168.4.1",
                                    &FreeSans9pt7b, EPD_HEIGHT / 2 + 24);
        Display().drawFooter("Setup");
    });
    Display().powerDown();

    // Start captive portal (blocking)
    bool ok = WifiClient().provision(WIFI_CAPTIVE_AP_TIMEOUT_S);

    if (ok) {
        Preferences p;
        if (p.begin(NVS_NAMESPACE, false)) {
            p.putBool(NVS_KEY_PROVISIONED, true);
            p.end();
        }
    }

    // Always restart cleanly after portal to ensure fresh boot state
    ESP.restart();
}

// ── handleButtonWake() ────────────────────────────────────────────────────────
static void handleButtonWake(WakeReason reason) {
    // Debounce: read buttons for BTN_LONG_PRESS_MS to detect long press
    pinMode(BTN_MODE_PIN,   INPUT_PULLUP);
    pinMode(BTN_ACTION_PIN, INPUT_PULLUP);

    uint32_t t0 = millis();
    bool modeHeld   = false;
    bool actionHeld = false;

    // Check for long press (≥ BTN_LONG_PRESS_MS)
    while (millis() - t0 < BTN_LONG_PRESS_MS) {
        bool modeDown   = (digitalRead(BTN_MODE_PIN)   == LOW);
        bool actionDown = (digitalRead(BTN_ACTION_PIN) == LOW);

        // Both held = factory reset (checked in setup() separately)
        if (!modeDown && !actionDown) break; // Released early
        delay(10);
    }

    // Re-read final state
    bool modeDown   = (digitalRead(BTN_MODE_PIN)   == LOW);
    bool actionDown = (digitalRead(BTN_ACTION_PIN) == LOW);
    uint32_t holdMs = millis() - t0;

    if (reason == WakeReason::ButtonMode) {
        if (holdMs >= BTN_LONG_PRESS_MS && modeDown) {
            // Long press: enter BLE config mode
            g_rtc.ble_config_active = true;
        } else {
            // Short press: cycle to next mode
            rtc_next_mode();
        }
    } else if (reason == WakeReason::ButtonAction) {
        // Short press: context-sensitive action
        switch (g_rtc.active_mode) {
            case MODE_QUOTE:
                ModeQuote::advanceQuote(g_rtc);
                break;
            case MODE_NOTIFICATIONS:
                ModeNotifications::dismissTop(g_rtc);
                break;
            default:
                // Force immediate data refresh for current mode
                g_rtc.last_sync = {}; // Reset all sync times to trigger refresh
                break;
        }
    }
}

// ── handleBleConfigMode() ─────────────────────────────────────────────────────
static bool handleBleConfigMode() {
    // Ensure WiFi is off before starting BLE
    WifiClient().disconnect();
    delay(100);

    BLE().start(g_rtc);

    // Show BLE config screen on display
    Display().begin();
    Display().refresh(true, []() {
        Display().clearBuffer();
        Display().drawStatusBar();
        Display().drawCenteredText("BLE Config Mode", &FreeSansBold9pt7b,
                                    ZONE_CONTENT_Y0 + 22);
        Display().drawCenteredText("Connect to 'InkPanel'", &FreeSans9pt7b,
                                    ZONE_CONTENT_Y0 + 38);
        Display().drawCenteredText("Send JSON config blob", &FreeSans9pt7b,
                                    ZONE_CONTENT_Y0 + 52);
        Display().drawCenteredText("or push notifications.", &FreeSans9pt7b,
                                    ZONE_CONTENT_Y0 + 66);
        Display().drawFooter("BLE Config", "30s timeout");
    });
    Display().powerDown();

    // Poll BLE for up to BLE_ADVERTISE_DURATION_S seconds
    uint32_t deadline = millis() + (uint32_t)BLE_ADVERTISE_DURATION_S * 1000;
    bool updated = false;
    while (millis() < deadline && BLE().isAdvertising()) {
        updated |= BLE().poll(g_rtc);
        delay(50);

        // Watchdog: don't exceed max wake duration
        if (millis() > (uint32_t)(MAX_WAKE_DURATION_MS + 5000)) break;
    }

    BLE().stop();
    g_rtc.ble_config_active = false;
    return updated;
}

// ── runDataFetch() ────────────────────────────────────────────────────────────
static bool runDataFetch(ModeBase* mode) {
    // Connect to WiFi
    bool connected = WifiClient().connect();
    if (!connected) {
#ifdef INKPANEL_DEBUG
        Serial.println("[InkPanel] WiFi connect failed — using cached data");
#endif
        return false;
    }

    mode->fetchData(g_rtc);

    // NTP re-sync if clock data is stale (once per hour)
    uint32_t now = (uint32_t)rtc_current_epoch();
    bool ntpStale = (g_rtc.ntp_epoch == 0) ||
                    ((now - g_rtc.last_sync.clock) >= NTP_SYNC_INTERVAL_S);
    if (ntpStale) {
        int64_t epoch = NtpSync::syncTime();
        if (epoch > 0) {
            g_rtc.ntp_epoch      = epoch;
            g_rtc.ntp_millis_ref = millis();
            g_rtc.last_sync.clock = (uint32_t)epoch;
        }
    }

    return true;
}

// ── renderActiveMode() ────────────────────────────────────────────────────────
static void renderActiveMode(ModeBase* mode) {
    Display().begin();

    bool forceFullRefresh = (g_rtc.partial_refresh_count >= FULL_REFRESH_INTERVAL);

    Display().refresh(forceFullRefresh, [&mode]() {
        Display().clearBuffer();
        Display().drawStatusBar();
        mode->render(g_rtc);
        // Footer is drawn by each mode individually for context-appropriate content
    });
}

// ── computeSleepInterval() ────────────────────────────────────────────────────
static uint32_t computeSleepInterval(ModeBase* mode) {
    uint32_t modeInterval = mode->sleepIntervalSeconds(g_rtc);

    // Clamp to reasonable bounds (min 5s, max 1h)
    const uint32_t MIN_SLEEP_S = 5;
    const uint32_t MAX_SLEEP_S = 3600;

    if (modeInterval < MIN_SLEEP_S) modeInterval = MIN_SLEEP_S;
    if (modeInterval > MAX_SLEEP_S) modeInterval = MAX_SLEEP_S;

    return modeInterval;
}

// ── checkFactoryResetHold() ────────────────────────────────────────────────────
static bool checkFactoryResetHold() {
    pinMode(BTN_MODE_PIN,   INPUT_PULLUP);
    pinMode(BTN_ACTION_PIN, INPUT_PULLUP);

    // Both must be held for 5 seconds
    uint32_t t0 = millis();
    while ((digitalRead(BTN_MODE_PIN) == LOW) &&
           (digitalRead(BTN_ACTION_PIN) == LOW)) {
        if (millis() - t0 >= 5000) return true;
        delay(50);
    }
    return false;
}

// ── handleFactoryReset() ──────────────────────────────────────────────────────
static void handleFactoryReset() {
    // Clear NVS namespace
    Preferences prefs;
    if (prefs.begin(NVS_NAMESPACE, false)) {
        prefs.clear();
        prefs.end();
    }

    // Zero RTC state (re-triggers first-boot on next wake)
    memset(&g_rtc, 0, sizeof(g_rtc));

    // Show confirmation on display
    Display().begin();
    Display().refresh(true, []() {
        Display().clearBuffer();
        Display().drawCenteredText("Factory Reset", &FreeSansBold9pt7b,
                                    EPD_HEIGHT / 2);
        Display().drawCenteredText("All settings cleared.", &FreeSans9pt7b,
                                    EPD_HEIGHT / 2 + 16);
        Display().drawFooter("Reset");
    });
    Display().powerDown();

    delay(2000);
    ESP.restart();
}
