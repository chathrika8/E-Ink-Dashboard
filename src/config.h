#pragma once
// =============================================================================
// InkPanel — Hardware Configuration
// All pin assignments, timing constants, and feature flags live here.
// =============================================================================

// -----------------------------------------------------------------------------
// E-Paper display — MH-ET LIVE 2.13" SSD1680, 4-wire SPI
// -----------------------------------------------------------------------------
#define EPD_CS      7   // SPI chip select (active LOW)
#define EPD_DC      3   // Data/Command select (LOW=cmd, HIGH=data)
#define EPD_RST     0   // Reset (active LOW, 10 ms pulse on init)
#define EPD_BUSY    1   // Busy signal (HIGH = display busy)
#define EPD_MOSI    6   // HW SPI MOSI
#define EPD_SCK     4   // HW SPI clock
#define EPD_MISO    -1  // Not connected (display is write-only)

#define EPD_SPI_FREQ    4000000   // 4 MHz SPI clock
#define EPD_WIDTH       250       // pixels (landscape after rotation=1)
#define EPD_HEIGHT      122       // pixels

// -----------------------------------------------------------------------------
// Display layout zones (landscape 250 × 122)
// -----------------------------------------------------------------------------
#define ZONE_STATUS_Y0      0
#define ZONE_STATUS_Y1      12
#define ZONE_CONTENT_Y0     14
#define ZONE_CONTENT_Y1     108
#define ZONE_FOOTER_Y0      110
#define ZONE_FOOTER_Y1      121

// Force a full refresh (flushes ghosting) every N partial refreshes
#define FULL_REFRESH_INTERVAL   10

// -----------------------------------------------------------------------------
// I2C bus — shared between AHT10 and any future I2C peripherals
// GPIO 20/21 are hardware UART0, repurposed here (USB-CDC handles serial).
// -----------------------------------------------------------------------------
#define I2C_SDA_PIN     20
#define I2C_SCL_PIN     21
#define I2C_FREQ_HZ     400000  // 400 kHz fast mode

// AHT10 temperature & humidity sensor
#define AHT10_I2C_ADDR  0x38    // Default address (ADDR pin LOW)
// Reading interval: refresh every wake cycle (sensor takes ~80 ms)
// Units reported: Celsius for temperature, % for relative humidity

// -----------------------------------------------------------------------------
// GPIO — Buttons (active LOW, external 10 kΩ pull-up to 3.3 V)
// -----------------------------------------------------------------------------
#define BTN_MODE_PIN    10  // Short press = next mode; Long press ≥2 s = BLE config
#define BTN_ACTION_PIN   5  // Force refresh, skip quote, dismiss notification; deep-sleep wake

#define BTN_LONG_PRESS_MS   2000  // ms to trigger long-press action
#define BTN_DEBOUNCE_MS       50  // ms debounce window

// -----------------------------------------------------------------------------
// GPIO — Miscellaneous
// -----------------------------------------------------------------------------
#define LED_BUILTIN_PIN   8   // Onboard blue LED (active HIGH) — desolder in production
#define BATTERY_ADC_PIN  -1   // No dedicated ADC pin in Rev 1; set GPIO# when available

// -----------------------------------------------------------------------------
// Power / sleep configuration
// -----------------------------------------------------------------------------
// Default deep-sleep interval (used when no mode-specific interval applies)
#define SLEEP_INTERVAL_DEFAULT_S    60      // 1 minute
#define SLEEP_INTERVAL_CLOCK_S      60      // Clock refreshes every minute
#define SLEEP_INTERVAL_WEATHER_S    1800    // Weather refreshes every 30 min
#define SLEEP_INTERVAL_QUOTE_S      3600    // Quote refreshes every hour
#define SLEEP_INTERVAL_CALENDAR_S   900     // Calendar refreshes every 15 min
#define SLEEP_INTERVAL_SPOTIFY_PLAY_S  30   // Spotify active polling
#define SLEEP_INTERVAL_SPOTIFY_IDLE_S  300  // Spotify idle polling
#define SLEEP_INTERVAL_NOTIFICATIONS_S 30   // Notification check
#define SLEEP_INTERVAL_SYSTEM_S     60      // System status refresh

// WiFi connection timeout
#define WIFI_CONNECT_TIMEOUT_MS     10000   // 10 seconds
#define WIFI_CAPTIVE_AP_TIMEOUT_S   180     // Config portal auto-close

// Maximum active wake time before forced sleep (watchdog)
#define MAX_WAKE_DURATION_MS        15000   // 15 seconds

// -----------------------------------------------------------------------------
// BLE GATT server UUIDs (128-bit, production-grade)
// -----------------------------------------------------------------------------
#define BLE_SERVICE_UUID        "4fafc201-1fb5-459e-8fcc-c5c9c331914b"
#define BLE_CHAR_CONFIG_UUID    "beb5483e-36e1-4688-b7f5-ea07361b26a8"
#define BLE_CHAR_NOTIF_UUID     "beb5483f-36e1-4688-b7f5-ea07361b26a8"
#define BLE_CHAR_STATUS_UUID    "beb54840-36e1-4688-b7f5-ea07361b26a8"
#define BLE_DEVICE_NAME         "InkPanel"
#define BLE_ADVERTISE_DURATION_S 30   // Auto-stop BLE advertising after 30 s

// -----------------------------------------------------------------------------
// NVS (Preferences) key names — keep ≤ 15 chars (NVS limitation)
// -----------------------------------------------------------------------------
#define NVS_NAMESPACE       "inkpanel"
#define NVS_KEY_OWM_KEY     "owm_key"       // OpenWeatherMap API key
#define NVS_KEY_OWM_LAT     "owm_lat"       // Latitude (string)
#define NVS_KEY_OWM_LON     "owm_lon"       // Longitude (string)
#define NVS_KEY_OWM_UNITS   "owm_units"     // "metric" or "imperial"
#define NVS_KEY_GCAL_ACCESS "gcal_access"   // Google Calendar access token
#define NVS_KEY_GCAL_REFRESH "gcal_refresh" // Google Calendar refresh token
#define NVS_KEY_GCAL_EXPIRY "gcal_expiry"   // Token expiry (unix timestamp)
#define NVS_KEY_SP_ACCESS   "sp_access"     // Spotify access token
#define NVS_KEY_SP_REFRESH  "sp_refresh"    // Spotify refresh token
#define NVS_KEY_SP_CLIENT   "sp_client_id"  // Spotify client ID
#define NVS_KEY_SP_EXPIRY   "sp_expiry"     // Spotify token expiry
#define NVS_KEY_TZ_OFFSET   "tz_offset"     // UTC offset in seconds (int32)
#define NVS_KEY_NTP_SERVER  "ntp_server"    // NTP server hostname
#define NVS_KEY_OTA_PASS    "ota_pass"      // OTA password
#define NVS_KEY_PROVISIONED "provisioned"   // bool: first-boot WiFi done

// -----------------------------------------------------------------------------
// External API configuration
// -----------------------------------------------------------------------------
#define NTP_SERVER_DEFAULT      "pool.ntp.org"
#define NTP_SYNC_INTERVAL_S     3600    // Re-sync NTP every hour
#define NTP_TIMEOUT_MS          5000

#define OWM_API_BASE    "https://api.openweathermap.org/data/2.5"
#define OWM_ICON_COUNT  9   // Number of mapped weather condition icons

#define GCAL_API_BASE   "https://www.googleapis.com/calendar/v3"
#define GCAL_TOKEN_URL  "https://oauth2.googleapis.com/token"
#define GCAL_MAX_EVENTS 3

#define SPOTIFY_API_BASE    "https://api.spotify.com/v1"
#define SPOTIFY_TOKEN_URL   "https://accounts.spotify.com/api/token"

#define ZENQUOTES_API_URL   "https://zenquotes.io/api/random"

// -----------------------------------------------------------------------------
// LittleFS paths
// -----------------------------------------------------------------------------
#define FS_QUOTES_PATH      "/quotes.json"
#define FS_WEATHER_CACHE    "/weather.json"
#define FS_CALENDAR_CACHE   "/calendar.json"
#define FS_SPOTIFY_CACHE    "/spotify.json"

// -----------------------------------------------------------------------------
// Display mode indices
// -----------------------------------------------------------------------------
#define MODE_CLOCK          0
#define MODE_WEATHER        1
#define MODE_QUOTE          2
#define MODE_CALENDAR       3
#define MODE_SPOTIFY        4
#define MODE_NOTIFICATIONS  5
#define MODE_SYSTEM         6
#define MODE_COUNT          7

// -----------------------------------------------------------------------------
// Firmware version
// -----------------------------------------------------------------------------
#define FW_VERSION_MAJOR    1
#define FW_VERSION_MINOR    0
#define FW_VERSION_PATCH    0
#define FW_VERSION_STR      "1.0.0"
