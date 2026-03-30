// =============================================================================
// InkPanel — Mode 0: Clock & Date
// Large HH:MM display with DD MMM YYYY + day-of-week.
// Partial refresh every 60 s; NTP re-sync on WiFi wake.
// =============================================================================
#include "mode_clock.h"
#include "../display/display_manager.h"
#include "../connectivity/ntp_sync.h"
#include <Arduino.h>
#include <Fonts/FreeMonoBold18pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSans9pt7b.h>

static const char* DAY_NAMES[]  = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
static const char* MON_NAMES[]  = {"Jan","Feb","Mar","Apr","May","Jun",
                                    "Jul","Aug","Sep","Oct","Nov","Dec"};

// ── Helpers ───────────────────────────────────────────────────────────────────
static void epochToComponents(int64_t epoch,
                               int* year, int* month, int* day,
                               int* hour, int* min, int* sec, int* wday) {
    // Zeller-style decomposition (no libc time functions — avoids TZ issues)
    int64_t d = epoch / 86400;
    int s     = (int)(epoch % 86400);
    if (s < 0) { s += 86400; d--; }
    *wday = (int)((d + 4) % 7); // 0=Sun

    *hour = s / 3600;
    *min  = (s % 3600) / 60;
    *sec  = s % 60;

    // Gregorian calendar
    int64_t z  = d + 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    int64_t doe = z - era * 146097;
    int64_t yoe = (doe - doe/1460 + doe/36524 - doe/146096) / 365;
    int64_t y   = yoe + era * 400;
    int64_t doy = doe - (365*yoe + yoe/4 - yoe/100);
    int64_t mp  = (5*doy + 2) / 153;
    int64_t md  = doy - (153*mp + 2)/5 + 1;
    int64_t mo  = mp + (mp < 10 ? 3 : -9);
    y += (mo <= 2);

    *year  = (int)y;
    *month = (int)mo;
    *day   = (int)md;
}

// ── render() ──────────────────────────────────────────────────────────────────
void ModeClock::render(RtcState& state) {
    auto& D = Display();
    D.clearBuffer();
    D.drawStatusBar();

    if (state.ntp_epoch == 0) {
        D.drawCenteredText("No Time Sync", &FreeSansBold9pt7b,
                           (ZONE_CONTENT_Y0 + ZONE_CONTENT_Y1) / 2 + 5);
        D.drawFooter(name(), "NTP needed");
        return;
    }

    int64_t localEpoch = rtc_current_epoch() + state.utc_offset_s;

    int year, month, day, hour, min, sec, wday;
    epochToComponents(localEpoch, &year, &month, &day, &hour, &min, &sec, &wday);

    drawLargeTime(hour, min);
    drawDateLine(localEpoch);

    // Footer: seconds indicator
    char secBuf[8];
    snprintf(secBuf, sizeof(secBuf), ":%02d", sec);
    D.drawFooter(name(), secBuf);
}

void ModeClock::drawLargeTime(int h, int m) {
    auto& D = Display();
    char buf[8];
    snprintf(buf, sizeof(buf), "%02d:%02d", h, m);

    // Large monospace font for the time
    const GFXfont* font = &FreeMonoBold18pt7b;
    D.drawCenteredText(buf, font,
                       ZONE_CONTENT_Y0 + 55); // baseline ~55px into content zone
}

void ModeClock::drawDateLine(int64_t epochLocal) {
    int year, month, day, hour, min, sec, wday;
    epochToComponents(epochLocal, &year, &month, &day, &hour, &min, &sec, &wday);

    char dateBuf[32];
    snprintf(dateBuf, sizeof(dateBuf), "%s  %02d %s %04d",
             DAY_NAMES[wday], day, MON_NAMES[month - 1], year);

    Display().drawCenteredText(dateBuf, &FreeSans9pt7b,
                                ZONE_CONTENT_Y0 + 75);
}

// ── fetchData() ───────────────────────────────────────────────────────────────
void ModeClock::fetchData(RtcState& state) {
    // Sync NTP time
    int64_t epoch = NtpSync::syncTime();
    if (epoch > 0) {
        state.ntp_epoch      = epoch;
        state.ntp_millis_ref = millis();
        state.last_sync.clock = (uint32_t)epoch;
    }
}

// ── isRefreshDue() ────────────────────────────────────────────────────────────
bool ModeClock::isRefreshDue(const RtcState& state) const {
    // Always true — wake every 60 s for time update
    // NTP re-sync only needed every hour
    return true;
}

// ── sleepIntervalSeconds() ────────────────────────────────────────────────────
uint32_t ModeClock::sleepIntervalSeconds(const RtcState& state) const {
    // Sleep until next minute boundary for clean HH:MM transitions
    if (state.ntp_epoch > 0) {
        int64_t epoch = rtc_current_epoch() + state.utc_offset_s;
        uint32_t secInMin = (uint32_t)(epoch % 60);
        uint32_t remaining = 60 - secInMin;
        return (remaining > 0 && remaining <= 60) ? remaining : SLEEP_INTERVAL_CLOCK_S;
    }
    return SLEEP_INTERVAL_CLOCK_S;
}
