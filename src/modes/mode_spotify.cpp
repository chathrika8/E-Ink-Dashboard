// =============================================================================
// InkPanel — Mode 4: Spotify Now Playing
// Track name, artist, progress bar, play/pause state.
// Falls back to Clock mode display when nothing is playing.
// =============================================================================
#include "mode_spotify.h"
#include "../display/display_manager.h"
#include "../display/icons.h"
#include "../connectivity/api_spotify.h"
#include <Arduino.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>

// ── render() ──────────────────────────────────────────────────────────────────
void ModeSpotify::render(RtcState& state) {
    auto& D = Display();
    D.clearBuffer();
    D.drawStatusBar();

    const SpotifyCache& sp = state.spotify;

    if (!sp.valid || sp.track[0] == '\0') {
        // Nothing playing — show fallback message
        D.drawCenteredText("Nothing playing", &FreeSansBold9pt7b,
                           (ZONE_CONTENT_Y0 + ZONE_CONTENT_Y1) / 2);
        D.drawCenteredText("Spotify idle", &FreeSans9pt7b,
                           (ZONE_CONTENT_Y0 + ZONE_CONTENT_Y1) / 2 + 16);
        D.drawFooter(name(), "Idle");
        return;
    }

    if (!ApiSpotify::isConfigured()) {
        D.drawCenteredText("Spotify", &FreeSansBold9pt7b, ZONE_CONTENT_Y0 + 18);
        D.drawCenteredText("Not configured.", &FreeSans9pt7b, ZONE_CONTENT_Y0 + 35);
        D.drawCenteredText("Set tokens via BLE.", &FreeSans9pt7b, ZONE_CONTENT_Y0 + 50);
        D.drawFooter(name(), "No auth");
        return;
    }

    // ── Play/Pause icon ───────────────────────────────────────────────────────
    int16_t iconX = 6;
    int16_t iconY = ZONE_CONTENT_Y0 + 6;
    if (sp.is_playing) {
        D.drawBitmap(iconX, iconY, icon_play_24, 24, 24);
    } else {
        D.drawBitmap(iconX, iconY, icon_pause_24, 24, 24);
    }

    // ── Track name ───────────────────────────────────────────────────────────
    D.raw().setFont(&FreeSansBold12pt7b);
    D.raw().setTextColor(GxEPD_BLACK);

    // Truncate track name to fit display width (after icon)
    char trackBuf[64];
    strncpy(trackBuf, sp.track, sizeof(trackBuf) - 1);
    trackBuf[sizeof(trackBuf) - 1] = '\0';
    int16_t maxW = EPD_WIDTH - iconX - 24 - 6;
    int16_t tx, ty; uint16_t tw, th;
    D.raw().getTextBounds(trackBuf, 0, 0, &tx, &ty, &tw, &th);
    while ((int16_t)tw > maxW && strlen(trackBuf) > 3) {
        trackBuf[strlen(trackBuf) - 1] = '\0';
        D.raw().getTextBounds(trackBuf, 0, 0, &tx, &ty, &tw, &th);
    }
    D.raw().setCursor(iconX + 28, ZONE_CONTENT_Y0 + 22);
    D.raw().print(trackBuf);
    if ((int16_t)tw > maxW) D.raw().print("…");

    // ── Artist name ───────────────────────────────────────────────────────────
    D.raw().setFont(&FreeSans9pt7b);
    D.raw().setCursor(iconX + 28, ZONE_CONTENT_Y0 + 38);
    char artistBuf[48];
    strncpy(artistBuf, sp.artist, sizeof(artistBuf) - 1);
    artistBuf[sizeof(artistBuf) - 1] = '\0';
    D.raw().getTextBounds(artistBuf, 0, 0, &tx, &ty, &tw, &th);
    while ((int16_t)tw > maxW && strlen(artistBuf) > 3) {
        artistBuf[strlen(artistBuf) - 1] = '\0';
        D.raw().getTextBounds(artistBuf, 0, 0, &tx, &ty, &tw, &th);
    }
    D.raw().print(artistBuf);

    // ── Progress bar ──────────────────────────────────────────────────────────
    uint8_t pct = 0;
    if (sp.duration_ms > 0) {
        pct = (uint8_t)min(100UL, (unsigned long)sp.progress_ms * 100 / sp.duration_ms);
    }

    int16_t barX = 6;
    int16_t barY = ZONE_CONTENT_Y0 + 50;
    int16_t barW = EPD_WIDTH - 12;
    int16_t barH = 6;
    D.drawProgressBar(barX, barY, barW, barH, pct);

    // Time labels below bar
    char timeBuf[16];
    uint32_t progS = sp.progress_ms / 1000;
    uint32_t durS  = sp.duration_ms / 1000;
    snprintf(timeBuf, sizeof(timeBuf), "%u:%02u", progS / 60, progS % 60);
    D.raw().setFont(nullptr);
    D.raw().setTextColor(GxEPD_BLACK);
    D.raw().setCursor(barX, barY + barH + 8);
    D.raw().print(timeBuf);

    snprintf(timeBuf, sizeof(timeBuf), "%u:%02u", durS / 60, durS % 60);
    D.raw().getTextBounds(timeBuf, 0, 0, &tx, &ty, &tw, &th);
    D.raw().setCursor(barX + barW - tw, barY + barH + 8);
    D.raw().print(timeBuf);

    D.drawFooter(name(), sp.is_playing ? "Playing" : "Paused");
}

// ── fetchData() ───────────────────────────────────────────────────────────────
void ModeSpotify::fetchData(RtcState& state) {
    ApiSpotify::fetch(state);
}

// ── isRefreshDue() ────────────────────────────────────────────────────────────
bool ModeSpotify::isRefreshDue(const RtcState& state) const {
    if (!state.spotify.valid) return true;
    uint32_t now = (uint32_t)rtc_current_epoch();
    uint32_t interval = state.spotify.is_playing
        ? SLEEP_INTERVAL_SPOTIFY_PLAY_S
        : SLEEP_INTERVAL_SPOTIFY_IDLE_S;
    return (now - state.last_sync.spotify) >= interval;
}

// ── sleepIntervalSeconds() ────────────────────────────────────────────────────
uint32_t ModeSpotify::sleepIntervalSeconds(const RtcState& state) const {
    return state.spotify.is_playing
        ? SLEEP_INTERVAL_SPOTIFY_PLAY_S
        : SLEEP_INTERVAL_SPOTIFY_IDLE_S;
}
