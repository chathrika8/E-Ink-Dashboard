// =============================================================================
// InkPanel — Google Calendar API Implementation
// =============================================================================
#include "api_calendar.h"
#include "../config.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <WiFiClientSecure.h>

bool ApiCalendar::isConfigured() {
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, true)) return false;
    String refresh = prefs.getString(NVS_KEY_GCAL_REFRESH, "");
    prefs.end();
    return refresh.length() > 0;
}

bool ApiCalendar::refreshAccessToken() {
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, false)) return false;

    String refreshToken = prefs.getString(NVS_KEY_GCAL_REFRESH, "");
    // Client ID is embedded via companion; stored as part of token setup
    String clientId     = prefs.getString("gcal_client_id", "");
    String clientSecret = prefs.getString("gcal_client_sec", "");

    if (refreshToken.isEmpty() || clientId.isEmpty()) {
        prefs.end();
        return false;
    }

    String payload = "grant_type=refresh_token"
                     "&refresh_token=" + refreshToken +
                     "&client_id=" + clientId +
                     "&client_secret=" + clientSecret;

    WiFiClientSecure wcs;
    wcs.setInsecure(); // Accept any cert — suitable for embedded; TODO: pin cert in production
    HTTPClient http;
    http.begin(wcs, GCAL_TOKEN_URL);
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");
    http.setTimeout(8000);
    int code = http.POST(payload);

    bool ok = false;
    if (code == 200) {
        JsonDocument doc;
        if (deserializeJson(doc, http.getStream()) == DeserializationError::Ok) {
            const char* access = doc["access_token"] | "";
            int expiresIn      = doc["expires_in"] | 3600;
            if (access[0]) {
                prefs.putString(NVS_KEY_GCAL_ACCESS, access);
                uint32_t expiry = (uint32_t)rtc_current_epoch() + expiresIn - 60;
                prefs.putUInt(NVS_KEY_GCAL_EXPIRY, expiry);
                ok = true;
            }
        }
    }

    http.end();
    prefs.end();
    return ok;
}

// Format an RFC3339 timestamp string into "Today HH:MM" or "DDD HH:MM"
static void formatEventTime(const char* rfc3339, uint32_t nowEpoch,
                             int32_t utcOffset, char* buf, size_t len) {
    // Parse ISO8601: "2024-03-15T14:30:00+01:00" or "2024-03-15T13:30:00Z"
    // Extract HH:MM from position 11-15
    if (strlen(rfc3339) < 16) {
        strncpy(buf, "--:--", len);
        return;
    }

    int h = (rfc3339[11]-'0')*10 + (rfc3339[12]-'0');
    int m = (rfc3339[14]-'0')*10 + (rfc3339[15]-'0');

    // Extract date YYYY-MM-DD for day comparison
    // (simplified — assumes UTC or handles offset separately)
    int year  = (rfc3339[0]-'0')*1000 + (rfc3339[1]-'0')*100 + (rfc3339[2]-'0')*10 + (rfc3339[3]-'0');
    int month = (rfc3339[5]-'0')*10 + (rfc3339[6]-'0');
    int day   = (rfc3339[8]-'0')*10 + (rfc3339[9]-'0');

    static const char* DAYS[] = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};

    uint32_t todayDay = (uint32_t)((nowEpoch + utcOffset) / 86400);

    // Approximate event day (Gregorian)
    // Days since epoch for event date
    int y = year, mo = month, d = day;
    if (mo < 3) { y--; mo += 12; }
    uint32_t eventDay = (uint32_t)(365*y + y/4 - y/100 + y/400 + (153*mo+8)/5 + d - 719469);

    int dayDiff = (int)(eventDay - todayDay);
    if (dayDiff == 0) {
        snprintf(buf, len, "Today %02d:%02d", h, m);
    } else if (dayDiff == 1) {
        snprintf(buf, len, "Tmrw %02d:%02d", h, m);
    } else {
        int wday = (int)((eventDay + 4) % 7);
        snprintf(buf, len, "%s %02d:%02d", DAYS[wday], h, m);
    }
}

bool ApiCalendar::fetch(RtcState& state) {
    if (!isConfigured()) return false;

    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, true)) return false;

    String accessToken = prefs.getString(NVS_KEY_GCAL_ACCESS, "");
    uint32_t expiry    = prefs.getUInt(NVS_KEY_GCAL_EXPIRY, 0);
    prefs.end();

    // Check if access token needs refreshing
    uint32_t now = (uint32_t)rtc_current_epoch();
    if (accessToken.isEmpty() || now >= expiry) {
        if (!refreshAccessToken()) {
            state.calendar.valid = false;
            return false;
        }
        // Reload token after refresh
        Preferences p2;
        p2.begin(NVS_NAMESPACE, true);
        accessToken = p2.getString(NVS_KEY_GCAL_ACCESS, "");
        p2.end();
    }

    if (accessToken.isEmpty()) return false;

    // Build RFC3339 time_min (now) and time_max (+7 days)
    // Simple ISO8601 UTC timestamp
    int64_t nowI  = (int64_t)now;
    int64_t maxI  = nowI + 7 * 86400;

    auto toISO = [](int64_t t, char* buf, size_t len) {
        int64_t d = t / 86400;
        int s = (int)(t % 86400);
        int h = s/3600, mi = (s%3600)/60, se = s%60;
        // Gregorian decomposition
        int64_t z = d + 719468;
        int64_t era = z / 146097;
        int64_t doe = z - era*146097;
        int64_t yoe = (doe - doe/1460 + doe/36524 - doe/146096) / 365;
        int64_t y   = yoe + era*400;
        int64_t doy = doe - (365*yoe + yoe/4 - yoe/100);
        int64_t mp  = (5*doy + 2)/153;
        int64_t md  = doy - (153*mp+2)/5 + 1;
        int64_t mo  = mp + (mp < 10 ? 3 : -9);
        y += (mo <= 2);
        snprintf(buf, len, "%04lld-%02lld-%02lldT%02d:%02d:%02dZ",
                 (long long)y, (long long)mo, (long long)md, h, mi, se);
    };

    char timeMin[32], timeMax[32];
    toISO(nowI, timeMin, sizeof(timeMin));
    toISO(maxI, timeMax, sizeof(timeMax));

    char urlBuf[512];
    snprintf(urlBuf, sizeof(urlBuf),
             "%s/calendars/primary/events"
             "?maxResults=%d&orderBy=startTime&singleEvents=true"
             "&timeMin=%s&timeMax=%s",
             GCAL_API_BASE, GCAL_MAX_EVENTS, timeMin, timeMax);

    WiFiClientSecure wcs;
    wcs.setInsecure();
    HTTPClient http;
    http.begin(wcs, urlBuf);
    http.addHeader("Authorization", "Bearer " + accessToken);
    http.setTimeout(8000);
    int code = http.GET();

    if (code != 200) {
        http.end();
        state.calendar.valid = false;
        return false;
    }

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, http.getStream());
    http.end();

    if (err) {
        state.calendar.valid = false;
        return false;
    }

    JsonArray items = doc["items"].as<JsonArray>();

    // Reset calendar cache
    memset(&state.calendar, 0, sizeof(state.calendar));

    if (items.isNull() || items.size() == 0) {
        state.calendar.all_clear = true;
        state.calendar.valid     = true;
        state.last_sync.calendar = now;
        return true;
    }

    int count = 0;
    for (JsonObject item : items) {
        if (count >= GCAL_MAX_EVENTS) break;

        const char* title = item["summary"] | "(No title)";
        strncpy(state.calendar.events[count].title, title,
                sizeof(state.calendar.events[count].title) - 1);

        // Event time: prefer dateTime, fall back to date
        const char* dt = item["start"]["dateTime"] | item["start"]["date"] | "";
        formatEventTime(dt, now, state.utc_offset_s,
                        state.calendar.events[count].time_str,
                        sizeof(state.calendar.events[count].time_str));

        state.calendar.events[count].valid = true;
        count++;
    }

    state.calendar.all_clear     = (count == 0);
    state.calendar.valid         = true;
    state.last_sync.calendar     = now;
    return true;
}
