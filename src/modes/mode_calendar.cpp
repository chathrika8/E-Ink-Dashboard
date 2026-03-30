// =============================================================================
// InkPanel — Mode 3: Google Calendar
// Shows next 3 upcoming events. Auto-refreshes access token via refresh token.
// =============================================================================
#include "mode_calendar.h"
#include "../display/display_manager.h"
#include "../connectivity/api_calendar.h"
#include <Arduino.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSans9pt7b.h>

// ── render() ──────────────────────────────────────────────────────────────────
void ModeCalendar::render(RtcState& state) {
    auto& D = Display();
    D.clearBuffer();
    D.drawStatusBar();

    const CalendarCache& cal = state.calendar;

    if (!cal.valid) {
        D.drawCenteredText("Calendar", &FreeSansBold9pt7b, ZONE_CONTENT_Y0 + 20);
        D.drawCenteredText("Not configured.", &FreeSans9pt7b,
                           ZONE_CONTENT_Y0 + 38);
        D.drawCenteredText("Set OAuth token via BLE.", &FreeSans9pt7b,
                           ZONE_CONTENT_Y0 + 52);
        D.drawFooter(name(), "No auth");
        return;
    }

    if (cal.all_clear) {
        D.drawCenteredText("All clear today", &FreeSansBold9pt7b,
                           (ZONE_CONTENT_Y0 + ZONE_CONTENT_Y1) / 2 + 5);
        D.drawFooter(name(), "15min");
        return;
    }

    // Event list — up to 3 events
    int16_t y = ZONE_CONTENT_Y0 + 14;
    const int16_t LINE_H = 28;
    int count = 0;

    for (int i = 0; i < GCAL_MAX_EVENTS && y < ZONE_CONTENT_Y1 - 10; i++) {
        const auto& ev = cal.events[i];
        if (!ev.valid) continue;

        // Time badge on the left
        D.raw().setFont(&FreeSansBold9pt7b);
        D.raw().setTextColor(GxEPD_BLACK);
        D.raw().setCursor(4, y);
        D.raw().print(ev.time_str);

        // Divider dot
        D.raw().setCursor(70, y);
        D.raw().print("·");

        // Event title (truncate to fit ~170 px)
        D.raw().setFont(&FreeSans9pt7b);
        // Truncate if needed
        char titleBuf[48];
        strncpy(titleBuf, ev.title, sizeof(titleBuf) - 1);
        titleBuf[sizeof(titleBuf) - 1] = '\0';
        // Measure and trim
        int16_t tx, ty; uint16_t tw, th;
        D.raw().getTextBounds(titleBuf, 0, 0, &tx, &ty, &tw, &th);
        while (tw > 165 && strlen(titleBuf) > 3) {
            titleBuf[strlen(titleBuf) - 1] = '\0';
            D.raw().getTextBounds(titleBuf, 0, 0, &tx, &ty, &tw, &th);
        }
        D.raw().setCursor(78, y);
        D.raw().print(titleBuf);
        if (tw > 165) D.raw().print("…");

        y += LINE_H;
        if (count < 2) {
            D.drawDivider(y - LINE_H/2, 2, EPD_WIDTH - 2);
        }
        count++;
    }

    D.drawFooter(name(), "15min");
}

// ── fetchData() ───────────────────────────────────────────────────────────────
void ModeCalendar::fetchData(RtcState& state) {
    ApiCalendar::fetch(state);
}

// ── isRefreshDue() ────────────────────────────────────────────────────────────
bool ModeCalendar::isRefreshDue(const RtcState& state) const {
    if (!state.calendar.valid) return true;
    uint32_t now = (uint32_t)rtc_current_epoch();
    return (now - state.last_sync.calendar) >= SLEEP_INTERVAL_CALENDAR_S;
}

// ── sleepIntervalSeconds() ────────────────────────────────────────────────────
uint32_t ModeCalendar::sleepIntervalSeconds(const RtcState& state) const {
    return SLEEP_INTERVAL_CALENDAR_S;
}
