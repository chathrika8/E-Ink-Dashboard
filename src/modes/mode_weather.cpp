// =============================================================================
// InkPanel — Mode 1: Weather
// Current conditions + 3-day forecast from OpenWeatherMap.
// Also shows local indoor temperature & humidity from the AHT10 sensor.
// Refreshes every 30 minutes.
// =============================================================================
#include "mode_weather.h"
#include "../display/display_manager.h"
#include "../display/icons.h"
#include "../connectivity/api_weather.h"
#include <Arduino.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSans9pt7b.h>

// ── render() ──────────────────────────────────────────────────────────────────
void ModeWeather::render(RtcState& state) {
    auto& D = Display();
    D.clearBuffer();
    D.drawStatusBar();

    const WeatherCache&  w   = state.weather;
    const SensorReading& sen = state.sensor;

    // If no OWM data but we have a local sensor, show indoor-only view
    if (!w.valid) {
        if (sen.valid) {
            // Indoor-only fallback
            char tBuf[20], hBuf[20];
            snprintf(tBuf, sizeof(tBuf), "%d.%02d\xB0""C",
                     sen.temp_c_x100 / 100, abs(sen.temp_c_x100 % 100));
            snprintf(hBuf, sizeof(hBuf), "%d.%02d%%",
                     sen.humidity_x100 / 100, sen.humidity_x100 % 100);
            D.drawCenteredText("Indoor", &FreeSansBold9pt7b, ZONE_CONTENT_Y0 + 22);
            D.drawCenteredText(tBuf, &FreeSansBold12pt7b, ZONE_CONTENT_Y0 + 50);
            D.drawCenteredText(hBuf, &FreeSans9pt7b,       ZONE_CONTENT_Y0 + 66);
            D.drawFooter(name(), "No OWM data");
        } else {
            D.drawCenteredText("Weather unavailable", &FreeSans9pt7b,
                               (ZONE_CONTENT_Y0 + ZONE_CONTENT_Y1) / 2 + 4);
            D.drawCenteredText("Check API key & WiFi", &FreeSans9pt7b,
                               (ZONE_CONTENT_Y0 + ZONE_CONTENT_Y1) / 2 + 18);
            D.drawFooter(name(), "No data");
        }
        return;
    }

    // ── Layout: outdoor (OWM) left column | indoor (AHT10) right column ──────
    // Vertical divider at x = 160 splits ~64% / 36%
    const int16_t DIV_X     = 160;
    const int16_t LEFT_MID  = DIV_X / 2;          // ~80
    const int16_t RIGHT_MID = DIV_X + (EPD_WIDTH - DIV_X) / 2; // ~205

    // ── Left: Outdoor (OWM) ───────────────────────────────────────────────────
    // Weather icon (24×24) top-left of content zone
    int16_t iconX = 4;
    int16_t iconY = ZONE_CONTENT_Y0 + 2;
    const uint8_t* icon = weather_icon_by_code(w.icon_code);
    D.drawBitmap(iconX, iconY, icon, 24, 24);

    // "Outdoor" label
    D.raw().setFont(nullptr);
    D.raw().setTextColor(GxEPD_BLACK);
    D.raw().setCursor(iconX + 28, iconY + 8);
    D.raw().print("Outdoor");

    // Condition text
    D.raw().setFont(&FreeSans9pt7b);
    D.raw().setCursor(iconX + 28, iconY + 22);
    D.raw().print(w.condition);

    // Outdoor temperature (large)
    char tempBuf[12];
    int tempInt  = w.temp_c_x10 / 10;
    int tempFrac = abs(w.temp_c_x10 % 10);
    snprintf(tempBuf, sizeof(tempBuf), "%d.%d\xB0", tempInt, tempFrac);
    D.raw().setFont(&FreeSansBold12pt7b);
    int16_t tx, ty; uint16_t tw, th;
    D.raw().getTextBounds(tempBuf, 0, 0, &tx, &ty, &tw, &th);
    D.raw().setCursor(LEFT_MID - (int16_t)tw / 2 - tx, ZONE_CONTENT_Y0 + 56);
    D.raw().print(tempBuf);

    // Secondary metrics (humidity, UV, wind) — compact
    char metBuf[40];
    snprintf(metBuf, sizeof(metBuf),
             "H:%d%% UV:%d W:%d",
             w.humidity, w.uv_index, w.wind_speed_x10 / 10);
    D.raw().setFont(nullptr);
    D.raw().getTextBounds(metBuf, 0, 0, &tx, &ty, &tw, &th);
    D.raw().setCursor(LEFT_MID - (int16_t)tw / 2, ZONE_CONTENT_Y0 + 68);
    D.raw().print(metBuf);

    // ── Vertical divider ──────────────────────────────────────────────────────
    D.raw().drawFastVLine(DIV_X, ZONE_CONTENT_Y0, ZONE_CONTENT_Y1 - ZONE_CONTENT_Y0 - 6, GxEPD_BLACK);

    // ── Right: Indoor (AHT10) ─────────────────────────────────────────────────
    D.raw().setFont(nullptr);
    D.raw().setTextColor(GxEPD_BLACK);
    D.raw().setCursor(DIV_X + 4, ZONE_CONTENT_Y0 + 8);
    D.raw().print("Indoor");

    if (sen.valid) {
        // Indoor temperature
        char iTempBuf[16];
        snprintf(iTempBuf, sizeof(iTempBuf), "%d.%02d\xB0",
                 sen.temp_c_x100 / 100, abs(sen.temp_c_x100 % 100));
        D.raw().setFont(&FreeSansBold9pt7b);
        D.raw().getTextBounds(iTempBuf, 0, 0, &tx, &ty, &tw, &th);
        D.raw().setCursor(RIGHT_MID - (int16_t)tw / 2 - tx, ZONE_CONTENT_Y0 + 36);
        D.raw().print(iTempBuf);

        // Indoor humidity
        char iHumBuf[12];
        snprintf(iHumBuf, sizeof(iHumBuf), "%d.%02d%%",
                 sen.humidity_x100 / 100, sen.humidity_x100 % 100);
        D.raw().setFont(nullptr);
        D.raw().getTextBounds(iHumBuf, 0, 0, &tx, &ty, &tw, &th);
        D.raw().setCursor(RIGHT_MID - (int16_t)tw / 2, ZONE_CONTENT_Y0 + 52);
        D.raw().print(iHumBuf);

        // Comfort indicator
        uint8_t humPct = (uint8_t)(sen.humidity_x100 / 100);
        const char* comfort =
            (humPct >= 40 && humPct <= 60) ? "Comfortable" :
            (humPct < 40)                  ? "Dry"         : "Humid";
        D.raw().setFont(nullptr);
        D.raw().getTextBounds(comfort, 0, 0, &tx, &ty, &tw, &th);
        D.raw().setCursor(RIGHT_MID - (int16_t)tw / 2, ZONE_CONTENT_Y0 + 68);
        D.raw().print(comfort);
    } else {
        D.raw().setFont(nullptr);
        D.raw().setCursor(DIV_X + 4, ZONE_CONTENT_Y0 + 36);
        D.raw().print("No sensor");
    }

    // ── Forecast strip divider ────────────────────────────────────────────────
    D.drawDivider(ZONE_CONTENT_Y0 + 72);

    // 3-day forecast (equal thirds of 250 px)
    int16_t colW = EPD_WIDTH / 3;
    int16_t forecastY0 = ZONE_CONTENT_Y0 + 74;
    for (int i = 0; i < 3; i++) {
        int16_t cx = i * colW + colW / 2;

        // Day name
        D.raw().setFont(&FreeSans9pt7b);
        D.raw().setTextColor(GxEPD_BLACK);
        int16_t tx, ty; uint16_t tw, th;
        D.raw().getTextBounds(w.forecast_day[i], 0, 0, &tx, &ty, &tw, &th);
        D.raw().setCursor(cx - tw/2 - tx, forecastY0 + 10);
        D.raw().print(w.forecast_day[i]);

        // Forecast icon (smaller, 16×16 — draw scaled)
        const uint8_t* fIcon = weather_icon_by_code(w.forecast_icon[i]);
        // Draw 16×16 portion of 24×24 icon
        D.raw().drawBitmap(cx - 8, forecastY0 + 12, fIcon, 16, 16, GxEPD_BLACK);

        // Hi / Lo
        char hlBuf[12];
        snprintf(hlBuf, sizeof(hlBuf), "%d/%d",
                 w.forecast_temp_hi[i] / 10,
                 w.forecast_temp_lo[i] / 10);
        D.raw().setFont(nullptr);
        D.raw().getTextBounds(hlBuf, 0, 0, &tx, &ty, &tw, &th);
        D.raw().setCursor(cx - tw/2, forecastY0 + 30);
        D.raw().print(hlBuf);

        // Column divider (not after last)
        if (i < 2) {
            D.drawDivider(forecastY0, (i+1)*colW, (i+1)*colW + 1);
            D.raw().drawFastVLine((i+1)*colW, forecastY0, ZONE_CONTENT_Y1 - forecastY0, GxEPD_BLACK);
        }
    }

    D.drawFooter(name(), "30min");
}

// ── fetchData() ───────────────────────────────────────────────────────────────
void ModeWeather::fetchData(RtcState& state) {
    ApiWeather::fetch(state);
}

// ── isRefreshDue() ────────────────────────────────────────────────────────────
bool ModeWeather::isRefreshDue(const RtcState& state) const {
    if (!state.weather.valid) return true;
    uint32_t now = (uint32_t)rtc_current_epoch();
    return (now - state.last_sync.weather) >= SLEEP_INTERVAL_WEATHER_S;
}

// ── sleepIntervalSeconds() ────────────────────────────────────────────────────
uint32_t ModeWeather::sleepIntervalSeconds(const RtcState& state) const {
    return SLEEP_INTERVAL_WEATHER_S;
}
