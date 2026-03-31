#pragma once
// =============================================================================
// InkPanel — RTC Memory Layout
// Variables stored in RTC_DATA_ATTR survive deep sleep.
// Total budget: ~8 KB on ESP32-C3 RTC SRAM.
// =============================================================================

#include <stdint.h>
#include "config.h"
#include <Arduino.h>
#include <cstring>

// Magic number to detect RTC state corruption / first boot
#define RTC_MAGIC   0xDEADBEEFU

// Maximum notifications in circular buffer
#define NOTIF_MAX_COUNT     5
#define NOTIF_MAX_LEN       80    // chars per notification (null-terminated)
#define NOTIF_SENDER_LEN    24    // chars for sender name

// Notification entry stored in RTC memory
struct NotifEntry {
    char    sender[NOTIF_SENDER_LEN];
    char    message[NOTIF_MAX_LEN];
    uint32_t timestamp;   // Unix epoch of receipt
    bool    unread;
};

// Per-mode last sync timestamps (index = mode number)
struct SyncTimes {
    uint32_t clock;         // Last NTP sync
    uint32_t weather;       // Last OWM fetch
    uint32_t quote;         // Last quote fetch/rotate
    uint32_t calendar;      // Last GCal fetch
    uint32_t spotify;       // Last Spotify poll
    uint32_t notifications; // Last BLE notification check
    uint32_t system;        // Last system status update
};

// Cached weather data (persists across sleep cycles)
struct WeatherCache {
    char    condition[32];      // e.g. "Clear", "Rain"
    int16_t temp_c_x10;         // Temperature × 10 (avoid float in RTC)
    uint8_t humidity;           // %
    uint8_t uv_index;
    uint16_t wind_speed_x10;    // km/h × 10
    char    icon_code[8];       // OWM icon code e.g. "01d"
    // 3-day forecast
    int16_t forecast_temp_hi[3];
    int16_t forecast_temp_lo[3];
    char    forecast_icon[3][8];
    char    forecast_day[3][4]; // "Mon", "Tue" etc.
    bool    valid;
};

// Cached calendar data
struct CalendarCache {
    struct Event {
        char    title[48];
        char    time_str[16];   // "Today 14:30" or "Mon 09:00"
        bool    valid;
    } events[GCAL_MAX_EVENTS];
    bool    all_clear;
    bool    valid;
};

// Local sensor reading from AHT10 (updated every wake cycle)
struct SensorReading {
    int16_t  temp_c_x100;   // Temperature × 100 (e.g. 2350 = 23.50 °C)
    uint16_t humidity_x100; // Relative humidity × 100 (e.g. 6125 = 61.25 %)
    bool     valid;         // false until first successful read
};

// Cached Spotify data
struct SpotifyCache {
    char    track[64];
    char    artist[48];
    uint32_t duration_ms;
    uint32_t progress_ms;
    bool    is_playing;
    bool    valid;
};

// =============================================================================
// Full RTC state structure — all members must be POD types
// =============================================================================
struct RtcState {
    uint32_t        magic;              // RTC_MAGIC — validates state integrity
    uint32_t        boot_count;         // Total wake cycles since power-on / factory reset

    // Active display mode
    uint8_t         active_mode;        // 0–6 (MODE_* constants)

    // Partial-refresh counter — trigger full refresh every FULL_REFRESH_INTERVAL
    uint8_t         partial_refresh_count;

    // Unix epoch (NTP) + millis reference for soft-RTC between syncs
    int64_t         ntp_epoch;          // Epoch at last NTP sync
    uint32_t        ntp_millis_ref;     // millis() value at time of NTP sync
    int32_t         utc_offset_s;       // Timezone UTC offset in seconds

    // Last-sync timestamps per mode
    SyncTimes       last_sync;

    // Notification circular buffer
    NotifEntry      notifications[NOTIF_MAX_COUNT];
    uint8_t         notif_head;         // Next write index
    uint8_t         notif_count;        // Unread notification count

    // Local sensor data (AHT10 — read on every wake, no WiFi needed)
    SensorReading   sensor;

    // Cached API data
    WeatherCache    weather;
    CalendarCache   calendar;
    SpotifyCache    spotify;

    // Current quote index (LittleFS bank rotation)
    uint16_t        quote_index;

    // Button state from last wake (used to disambiguate hold vs tap)
    uint8_t         last_wake_pin;      // GPIO that triggered wake, 0 = timer

    // OTA in progress flag
    bool            ota_requested;

    // BLE config mode active flag
    bool            ble_config_active;
};

// =============================================================================
// RTC storage — single global instance in RTC SRAM
// =============================================================================
extern RTC_DATA_ATTR RtcState g_rtc;

// Call once at startup to check magic and zero-init if corrupted/first-boot
inline void rtc_init_if_needed() {
    if (g_rtc.magic != RTC_MAGIC) {
        // First boot or corruption — zero everything and set defaults
        memset(&g_rtc, 0, sizeof(g_rtc));
        g_rtc.magic             = RTC_MAGIC;
        g_rtc.active_mode       = MODE_CLOCK;
        g_rtc.utc_offset_s      = 0;
        g_rtc.partial_refresh_count = FULL_REFRESH_INTERVAL; // Force full refresh on first draw
    }
}

// Returns current epoch based on stored NTP time + millis drift correction
inline int64_t rtc_current_epoch() {
    if (g_rtc.ntp_epoch == 0) return 0;
    uint32_t elapsed_ms = millis() - g_rtc.ntp_millis_ref;
    return g_rtc.ntp_epoch + (int64_t)(elapsed_ms / 1000);
}

// Advance mode with wrap-around
inline void rtc_next_mode() {
    g_rtc.active_mode = (g_rtc.active_mode + 1) % MODE_COUNT;
    // Force a full refresh when switching modes
    g_rtc.partial_refresh_count = FULL_REFRESH_INTERVAL;
}

// Push a new notification into the circular buffer
inline void rtc_push_notification(const char* sender, const char* message) {
    uint8_t idx = g_rtc.notif_head % NOTIF_MAX_COUNT;
    strncpy(g_rtc.notifications[idx].sender,  sender,  NOTIF_SENDER_LEN - 1);
    strncpy(g_rtc.notifications[idx].message, message, NOTIF_MAX_LEN - 1);
    g_rtc.notifications[idx].sender[NOTIF_SENDER_LEN - 1]  = '\0';
    g_rtc.notifications[idx].message[NOTIF_MAX_LEN - 1]    = '\0';
    g_rtc.notifications[idx].timestamp = (uint32_t)rtc_current_epoch();
    g_rtc.notifications[idx].unread    = true;
    g_rtc.notif_head = (g_rtc.notif_head + 1) % NOTIF_MAX_COUNT;
    if (g_rtc.notif_count < NOTIF_MAX_COUNT) g_rtc.notif_count++;
}
