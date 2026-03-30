// =============================================================================
// InkPanel — Mode 1: Weather
// Current conditions + 3-day forecast from OpenWeatherMap.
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

    const WeatherCache& w = state.weather;

    if (!w.valid) {
        D.drawCenteredText("Weather unavailable", &FreeSans9pt7b,
                           (ZONE_CONTENT_Y0 + ZONE_CONTENT_Y1) / 2 + 4);
        D.drawCenteredText("Check API key & WiFi", &FreeSans9pt7b,
                           (ZONE_CONTENT_Y0 + ZONE_CONTENT_Y1) / 2 + 18);
        D.drawFooter(name(), "No data");
        return;
    }

    // ── Main condition area (left half) ──────────────────────────────────────
    // Weather icon  (24×24) at top-left of content zone
    int16_t iconX = 6;
    int16_t iconY = ZONE_CONTENT_Y0 + 2;
    const uint8_t* icon = weather_icon_by_code(w.icon_code);
    D.drawBitmap(iconX, iconY, icon, 24, 24);

    // Condition text next to icon
    D.raw().setFont(&FreeSans9pt7b);
    D.raw().setTextColor(GxEPD_BLACK);
    D.raw().setCursor(iconX + 28, iconY + 14);
    D.raw().print(w.condition);

    // Temperature — large, bold
    char tempBuf[12];
    int tempInt  = w.temp_c_x10 / 10;
    int tempFrac = abs(w.temp_c_x10 % 10);
    snprintf(tempBuf, sizeof(tempBuf), "%d.%d\xB0", tempInt, tempFrac); // °
    D.drawCenteredText(tempBuf, &FreeSansBold12pt7b, ZONE_CONTENT_Y0 + 50);

    // Secondary metrics row
    char metricsBuf[48];
    snprintf(metricsBuf, sizeof(metricsBuf),
             "H:%d%%  UV:%d  W:%d.%dkm/h",
             w.humidity, w.uv_index,
             w.wind_speed_x10 / 10, w.wind_speed_x10 % 10);
    D.drawCenteredText(metricsBuf, &FreeSans9pt7b, ZONE_CONTENT_Y0 + 66);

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
