// =============================================================================
// InkPanel — Spotify Web API Implementation
// =============================================================================
#include "api_spotify.h"
#include "../config.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <WiFiClientSecure.h>
#include <base64.h>

bool ApiSpotify::isConfigured() {
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, true)) return false;
    String refresh = prefs.getString(NVS_KEY_SP_REFRESH, "");
    prefs.end();
    return refresh.length() > 0;
}

bool ApiSpotify::refreshAccessToken() {
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, false)) return false;

    String refreshToken = prefs.getString(NVS_KEY_SP_REFRESH, "");
    String clientId     = prefs.getString(NVS_KEY_SP_CLIENT, "");

    if (refreshToken.isEmpty() || clientId.isEmpty()) {
        prefs.end();
        return false;
    }

    // Spotify PKCE refresh: client_id + refresh_token, no client_secret
    String payload = "grant_type=refresh_token"
                     "&refresh_token=" + refreshToken +
                     "&client_id=" + clientId;

    WiFiClientSecure wcs;
    wcs.setInsecure();
    HTTPClient http;
    http.begin(wcs, SPOTIFY_TOKEN_URL);
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");
    http.setTimeout(8000);
    int code = http.POST(payload);

    bool ok = false;
    if (code == 200) {
        JsonDocument doc;
        if (deserializeJson(doc, http.getStream()) == DeserializationError::Ok) {
            const char* access = doc["access_token"] | "";
            int expiresIn      = doc["expires_in"] | 3600;
            const char* newRefresh = doc["refresh_token"] | "";

            if (access[0]) {
                prefs.putString(NVS_KEY_SP_ACCESS, access);
                uint32_t expiry = (uint32_t)rtc_current_epoch() + expiresIn - 60;
                prefs.putUInt(NVS_KEY_SP_EXPIRY, expiry);
                // Spotify may rotate refresh token
                if (newRefresh[0]) {
                    prefs.putString(NVS_KEY_SP_REFRESH, newRefresh);
                }
                ok = true;
            }
        }
    }

    http.end();
    prefs.end();
    return ok;
}

bool ApiSpotify::fetch(RtcState& state) {
    if (!isConfigured()) {
        state.spotify.valid = false;
        return false;
    }

    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, true)) return false;

    String accessToken = prefs.getString(NVS_KEY_SP_ACCESS, "");
    uint32_t expiry    = prefs.getUInt(NVS_KEY_SP_EXPIRY, 0);
    prefs.end();

    uint32_t now = (uint32_t)rtc_current_epoch();
    if (accessToken.isEmpty() || now >= expiry) {
        if (!refreshAccessToken()) {
            state.spotify.valid = false;
            return false;
        }
        Preferences p2;
        p2.begin(NVS_NAMESPACE, true);
        accessToken = p2.getString(NVS_KEY_SP_ACCESS, "");
        p2.end();
    }

    if (accessToken.isEmpty()) {
        state.spotify.valid = false;
        return false;
    }

    WiFiClientSecure wcs;
    wcs.setInsecure();
    HTTPClient http;
    http.begin(wcs, SPOTIFY_API_BASE "/me/player/currently-playing");
    http.addHeader("Authorization", "Bearer " + accessToken);
    http.setTimeout(8000);
    int code = http.GET();

    if (code == 204) {
        // 204 = nothing playing
        state.spotify.is_playing  = false;
        state.spotify.track[0]    = '\0';
        state.spotify.artist[0]   = '\0';
        state.spotify.valid       = true;
        state.last_sync.spotify   = now;
        http.end();
        return true;
    }

    if (code != 200) {
        http.end();
        state.spotify.valid = false;
        return false;
    }

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, http.getStream());
    http.end();

    if (err) {
        state.spotify.valid = false;
        return false;
    }

    state.spotify.is_playing  = doc["is_playing"] | false;
    state.spotify.progress_ms = doc["progress_ms"] | 0UL;

    const char* track = doc["item"]["name"] | "";
    strncpy(state.spotify.track, track, sizeof(state.spotify.track) - 1);
    state.spotify.track[sizeof(state.spotify.track) - 1] = '\0';

    // First artist
    const char* artist = doc["item"]["artists"][0]["name"] | "";
    strncpy(state.spotify.artist, artist, sizeof(state.spotify.artist) - 1);
    state.spotify.artist[sizeof(state.spotify.artist) - 1] = '\0';

    state.spotify.duration_ms = doc["item"]["duration_ms"] | 0UL;
    state.spotify.valid       = true;
    state.last_sync.spotify   = now;
    return true;
}
