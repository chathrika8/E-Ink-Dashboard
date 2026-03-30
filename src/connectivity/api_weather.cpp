// =============================================================================
// InkPanel — OpenWeatherMap API Implementation
// OWM free tier: current + 5-day/3-hour forecast.
// =============================================================================
#include "api_weather.h"
#include "../config.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>

bool ApiWeather::isConfigured() {
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, true)) return false;
    String key = prefs.getString(NVS_KEY_OWM_KEY, "");
    prefs.end();
    return key.length() > 0;
}

static const char* DAY_NAMES[] = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};

bool ApiWeather::fetch(RtcState& state) {
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, true)) return false;

    String apiKey = prefs.getString(NVS_KEY_OWM_KEY, "");
    String lat    = prefs.getString(NVS_KEY_OWM_LAT, "0.0");
    String lon    = prefs.getString(NVS_KEY_OWM_LON, "0.0");
    String units  = prefs.getString(NVS_KEY_OWM_UNITS, "metric");
    prefs.end();

    if (apiKey.isEmpty()) return false;

    // ── Current weather ───────────────────────────────────────────────────────
    char urlBuf[256];
    snprintf(urlBuf, sizeof(urlBuf),
             "%s/weather?lat=%s&lon=%s&units=%s&appid=%s",
             OWM_API_BASE, lat.c_str(), lon.c_str(), units.c_str(), apiKey.c_str());

    HTTPClient http;
    http.begin(urlBuf);
    http.setTimeout(8000);
    int httpCode = http.GET();

    if (httpCode != 200) {
        http.end();
        return false;
    }

    // Stream-parse current weather
    {
        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, http.getStream());
        http.end();
        if (err) return false;

        // Temperature (already in requested units)
        float tempF = doc["main"]["temp"] | 0.0f;
        state.weather.temp_c_x10 = (int16_t)(tempF * 10.0f);

        state.weather.humidity    = doc["main"]["humidity"] | 0;
        state.weather.wind_speed_x10 = (uint16_t)(((float)(doc["wind"]["speed"] | 0.0f)) * 10.0f);

        // Condition string
        const char* cond = doc["weather"][0]["main"] | "Unknown";
        strncpy(state.weather.condition, cond, sizeof(state.weather.condition) - 1);

        // Icon code
        const char* iconCode = doc["weather"][0]["icon"] | "01d";
        strncpy(state.weather.icon_code, iconCode, sizeof(state.weather.icon_code) - 1);
    }

    // ── UV Index (separate OWM call) ─────────────────────────────────────────
    snprintf(urlBuf, sizeof(urlBuf),
             "%s/uvi?lat=%s&lon=%s&appid=%s",
             OWM_API_BASE, lat.c_str(), lon.c_str(), apiKey.c_str());
    http.begin(urlBuf);
    http.setTimeout(5000);
    if (http.GET() == 200) {
        JsonDocument uvDoc;
        if (deserializeJson(uvDoc, http.getStream()) == DeserializationError::Ok) {
            state.weather.uv_index = (uint8_t)((float)(uvDoc["value"] | 0.0f) + 0.5f);
        }
    }
    http.end();

    // ── 5-day forecast (3h steps — pick noon entries for 3 days) ─────────────
    snprintf(urlBuf, sizeof(urlBuf),
             "%s/forecast?lat=%s&lon=%s&units=%s&cnt=24&appid=%s",
             OWM_API_BASE, lat.c_str(), lon.c_str(), units.c_str(), apiKey.c_str());
    http.begin(urlBuf);
    http.setTimeout(8000);
    httpCode = http.GET();

    if (httpCode == 200) {
        JsonDocument foreDoc;
        DeserializationError err = deserializeJson(foreDoc, http.getStream());
        http.end();

        if (!err) {
            JsonArray list = foreDoc["list"].as<JsonArray>();

            // We want one representative entry per day (days 1, 2, 3 from now)
            int daysFilled = 0;
            uint32_t today  = (uint32_t)(rtc_current_epoch() / 86400);

            for (JsonObject entry : list) {
                if (daysFilled >= 3) break;

                uint32_t dt   = entry["dt"] | 0UL;
                uint32_t eDay = dt / 86400;
                int dayOff    = (int)(eDay - today);

                if (dayOff < 1 || dayOff > 3) continue;
                int idx = dayOff - 1;
                if (state.weather.forecast_day[idx][0] != '\0') continue; // Already filled

                float hi = entry["main"]["temp_max"] | 0.0f;
                float lo = entry["main"]["temp_min"] | 0.0f;
                state.weather.forecast_temp_hi[idx] = (int16_t)(hi * 10.0f);
                state.weather.forecast_temp_lo[idx] = (int16_t)(lo * 10.0f);

                const char* fIcon = entry["weather"][0]["icon"] | "01d";
                strncpy(state.weather.forecast_icon[idx], fIcon,
                        sizeof(state.weather.forecast_icon[idx]) - 1);

                // Day name from epoch
                int wday = (int)((eDay + 4) % 7);
                strncpy(state.weather.forecast_day[idx], DAY_NAMES[wday],
                        sizeof(state.weather.forecast_day[idx]) - 1);

                daysFilled++;
            }
        }
    } else {
        http.end();
    }

    state.weather.valid     = true;
    state.last_sync.weather = (uint32_t)rtc_current_epoch();
    return true;
}
