// =============================================================================
// InkPanel — Mode 5: Notification Inbox
// Displays up to 5 BLE-received notifications. BTN_ACTION dismisses top item.
// =============================================================================
#include "mode_notifications.h"
#include "../display/display_manager.h"
#include <Arduino.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSans9pt7b.h>

static const char* DAY_NAMES[] = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
static const char* MON_NAMES[] = {"Jan","Feb","Mar","Apr","May","Jun",
                                    "Jul","Aug","Sep","Oct","Nov","Dec"};

static void formatTimestamp(uint32_t epoch, uint32_t now, char* buf, size_t len) {
    if (epoch == 0) { strncpy(buf, "--:--", len); return; }
    uint32_t age = now > epoch ? now - epoch : 0;
    if (age < 3600) {
        snprintf(buf, len, "%um ago", age / 60);
    } else if (age < 86400) {
        int h = (epoch / 3600) % 24;
        int m = (epoch / 60) % 60;
        snprintf(buf, len, "%02d:%02d", h, m);
    } else {
        // Date
        int64_t d = (int64_t)epoch / 86400;
        // Simplified date — just show day-of-week
        int wday = (int)((d + 4) % 7);
        snprintf(buf, len, "%s", DAY_NAMES[wday]);
    }
}

// ── render() ──────────────────────────────────────────────────────────────────
void ModeNotifications::render(RtcState& state) {
    auto& D = Display();
    D.clearBuffer();
    D.drawStatusBar();

    if (state.notif_count == 0) {
        D.drawCenteredText("No notifications", &FreeSansBold9pt7b,
                           (ZONE_CONTENT_Y0 + ZONE_CONTENT_Y1) / 2 + 5);
        D.drawFooter(name(), "BLE inbox");
        return;
    }

    uint32_t now = (uint32_t)rtc_current_epoch();
    int16_t y = ZONE_CONTENT_Y0 + 14;
    const int16_t ENTRY_H = 20;
    int shown = 0;

    // Walk circular buffer newest-first
    for (int i = 0; i < NOTIF_MAX_COUNT && y < ZONE_CONTENT_Y1 - 2; i++) {
        // Index from newest (head - 1) backwards
        int idx = ((int)state.notif_head - 1 - i + NOTIF_MAX_COUNT) % NOTIF_MAX_COUNT;
        const NotifEntry& n = state.notifications[idx];
        if (n.sender[0] == '\0' && n.message[0] == '\0') continue;

        // Unread indicator dot
        if (n.unread) {
            D.raw().fillCircle(5, y - 3, 3, GxEPD_BLACK);
        }

        // Sender (bold)
        D.raw().setFont(&FreeSansBold9pt7b);
        D.raw().setTextColor(GxEPD_BLACK);
        D.raw().setCursor(12, y);
        D.raw().print(n.sender[0] ? n.sender : "Unknown");

        // Timestamp (right-aligned)
        char tsBuf[12];
        formatTimestamp(n.timestamp, now, tsBuf, sizeof(tsBuf));
        int16_t tx, ty; uint16_t tw, th;
        D.raw().getTextBounds(tsBuf, 0, 0, &tx, &ty, &tw, &th);
        D.raw().setCursor(EPD_WIDTH - (int16_t)tw - 3, y);
        D.raw().print(tsBuf);

        y += 12;

        // Message (truncated to one line)
        D.raw().setFont(&FreeSans9pt7b);
        char msgBuf[80];
        strncpy(msgBuf, n.message, sizeof(msgBuf) - 1);
        msgBuf[sizeof(msgBuf) - 1] = '\0';
        D.raw().getTextBounds(msgBuf, 0, 0, &tx, &ty, &tw, &th);
        while ((int16_t)tw > EPD_WIDTH - 16 && strlen(msgBuf) > 3) {
            msgBuf[strlen(msgBuf) - 1] = '\0';
            D.raw().getTextBounds(msgBuf, 0, 0, &tx, &ty, &tw, &th);
        }
        D.raw().setCursor(12, y);
        D.raw().print(msgBuf);
        if ((int16_t)tw > EPD_WIDTH - 16) D.raw().print("…");

        y += ENTRY_H;
        shown++;

        if (shown < (int)state.notif_count && y < ZONE_CONTENT_Y1 - 2) {
            D.drawDivider(y - 4, 2, EPD_WIDTH - 2);
        }
    }

    char cntBuf[16];
    snprintf(cntBuf, sizeof(cntBuf), "%u unread", state.notif_count);
    D.drawFooter(name(), cntBuf);
}

// ── dismissTop() ─────────────────────────────────────────────────────────────
void ModeNotifications::dismissTop(RtcState& state) {
    if (state.notif_count == 0) return;

    // Mark the most recent notification as read
    int idx = ((int)state.notif_head - 1 + NOTIF_MAX_COUNT) % NOTIF_MAX_COUNT;
    if (state.notifications[idx].unread) {
        state.notifications[idx].unread = false;
        if (state.notif_count > 0) state.notif_count--;
    }
}

// ── fetchData() ───────────────────────────────────────────────────────────────
void ModeNotifications::fetchData(RtcState& state) {
    // Notifications come via BLE push — no polling needed
    state.last_sync.notifications = (uint32_t)rtc_current_epoch();
}

// ── isRefreshDue() ────────────────────────────────────────────────────────────
bool ModeNotifications::isRefreshDue(const RtcState& state) const {
    return false; // Notifications are event-driven; no periodic fetch
}

// ── sleepIntervalSeconds() ────────────────────────────────────────────────────
uint32_t ModeNotifications::sleepIntervalSeconds(const RtcState& state) const {
    return SLEEP_INTERVAL_NOTIFICATIONS_S;
}
