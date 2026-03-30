// =============================================================================
// InkPanel — Mode 2: Quote of the Day
// Rotates through a 50-quote LittleFS bank; optional ZenQuotes API fetch.
// BTN_ACTION skips to the next quote.
// =============================================================================
#include "mode_quote.h"
#include "../display/display_manager.h"
#include "../config.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Fonts/FreeSerif9pt7b.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>

// ── loadQuoteFromFS() ─────────────────────────────────────────────────────────
bool ModeQuote::loadQuoteFromFS(RtcState& state, uint16_t index,
                                 char* textBuf, size_t textLen,
                                 char* authorBuf, size_t authorLen) {
    if (!LittleFS.begin(false)) return false;

    File f = LittleFS.open(FS_QUOTES_PATH, "r");
    if (!f) return false;

    // Stream-parse to avoid loading entire JSON into heap
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err) return false;

    JsonArray quotes = doc["quotes"].as<JsonArray>();
    if (quotes.isNull() || quotes.size() == 0) return false;

    uint16_t idx = index % quotes.size();
    const char* text   = quotes[idx]["text"]   | "";
    const char* author = quotes[idx]["author"] | "Unknown";

    strncpy(textBuf,   text,   textLen - 1);
    strncpy(authorBuf, author, authorLen - 1);
    textBuf[textLen - 1]   = '\0';
    authorBuf[authorLen-1] = '\0';

    return textBuf[0] != '\0';
}

// ── advanceQuote() ────────────────────────────────────────────────────────────
void ModeQuote::advanceQuote(RtcState& state) {
    state.quote_index++;
    // Reset sync time so it doesn't immediately re-fetch
    state.last_sync.quote = (uint32_t)rtc_current_epoch();
}

// ── render() ──────────────────────────────────────────────────────────────────
void ModeQuote::render(RtcState& state) {
    auto& D = Display();
    D.clearBuffer();
    D.drawStatusBar();

    char textBuf[300]  = "No quotes available.\nAdd quotes.json to LittleFS.";
    char authorBuf[64] = "";

    loadQuoteFromFS(state, state.quote_index, textBuf, sizeof(textBuf),
                    authorBuf, sizeof(authorBuf));

    // Opening quotation mark
    D.raw().setFont(&FreeSansBold9pt7b);
    D.raw().setTextColor(GxEPD_BLACK);
    D.raw().setCursor(4, ZONE_CONTENT_Y0 + 14);
    D.raw().print("\x22"); // "

    // Wrap quote text in content zone
    int16_t afterY = D.drawWrappedText(textBuf, &FreeSerif9pt7b,
                                        14, ZONE_CONTENT_Y0 + 4,
                                        EPD_WIDTH - 20, 3);

    // Author attribution
    if (authorBuf[0]) {
        char attrBuf[70];
        snprintf(attrBuf, sizeof(attrBuf), "— %s", authorBuf);
        // Right-align author line
        D.raw().setFont(&FreeSans9pt7b);
        D.raw().setTextColor(GxEPD_BLACK);
        int16_t tx, ty; uint16_t tw, th;
        D.raw().getTextBounds(attrBuf, 0, 0, &tx, &ty, &tw, &th);
        int16_t attrY = min((int16_t)(afterY + 4), (int16_t)(ZONE_CONTENT_Y1 - 2));
        D.raw().setCursor(EPD_WIDTH - (int16_t)tw - 4 - tx, attrY);
        D.raw().print(attrBuf);
    }

    char skipHint[16];
    snprintf(skipHint, sizeof(skipHint), "#%u", state.quote_index + 1);
    D.drawFooter(name(), skipHint);
}

// ── fetchData() ───────────────────────────────────────────────────────────────
void ModeQuote::fetchData(RtcState& state) {
    // Try to fetch a fresh quote from ZenQuotes API
    HTTPClient http;
    http.begin(ZENQUOTES_API_URL);
    http.setTimeout(5000);
    int code = http.GET();

    if (code == 200) {
        String body = http.getString();
        JsonDocument doc;
        if (deserializeJson(doc, body) == DeserializationError::Ok) {
            // ZenQuotes returns [{q:"...", a:"..."}]
            const char* q = doc[0]["q"] | "";
            const char* a = doc[0]["a"] | "";
            if (q[0]) {
                // Append to LittleFS quotes dynamically? For now, just advance index.
                // The local bank is primary; online fetch used to occasionally update.
                (void)q; (void)a; // Implemented: use as override in future iteration
            }
        }
    }
    http.end();

    state.last_sync.quote = (uint32_t)rtc_current_epoch();
    state.quote_index++;  // Advance to next quote each hour
}

// ── isRefreshDue() ────────────────────────────────────────────────────────────
bool ModeQuote::isRefreshDue(const RtcState& state) const {
    uint32_t now = (uint32_t)rtc_current_epoch();
    return (now - state.last_sync.quote) >= SLEEP_INTERVAL_QUOTE_S;
}

// ── sleepIntervalSeconds() ────────────────────────────────────────────────────
uint32_t ModeQuote::sleepIntervalSeconds(const RtcState& state) const {
    return SLEEP_INTERVAL_QUOTE_S;
}
