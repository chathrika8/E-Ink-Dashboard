// =============================================================================
// InkPanel — Display Manager Implementation
// =============================================================================

#include "display_manager.h"
#include <Arduino.h>
#include <functional>

// ── Singleton ─────────────────────────────────────────────────────────────────
DisplayManager& DisplayManager::instance() {
    static DisplayManager dm;
    return dm;
}

DisplayManager::DisplayManager()
    : _spi(FSPI),
      _display(GxEPD2_213_BN(EPD_CS, EPD_DC, EPD_RST, EPD_BUSY)),
      _initialised(false)
{}

// ── begin() ───────────────────────────────────────────────────────────────────
void DisplayManager::begin() {
    if (_initialised) return;

    // Start hardware SPI on FSPI bus with display pins
    _spi.begin(EPD_SCK, EPD_MISO, EPD_MOSI, EPD_CS);

    // Attach the SPI instance to the display driver
    _display.epd2.selectSPI(_spi, SPISettings(EPD_SPI_FREQ, MSBFIRST, SPI_MODE0));

    // Init: serial baud for diag (0 = silent), initial=true, reset_duration=10ms
    _display.init(0, true, 10, false);

    // Landscape: 250 wide × 122 high
    _display.setRotation(1);

    _initialised = true;
}

// ── powerDown() ───────────────────────────────────────────────────────────────
void DisplayManager::powerDown() {
    _display.powerOff();
    _spi.end();

    // Float pins to prevent leakage during deep sleep
    pinMode(EPD_CS,   INPUT);
    pinMode(EPD_DC,   INPUT);
    pinMode(EPD_MOSI, INPUT);
    pinMode(EPD_SCK,  INPUT);
    // RST and BUSY are left as-is (RST stays HIGH; BUSY is driven by display)

    _initialised = false;
}

// ── refresh() ─────────────────────────────────────────────────────────────────
bool DisplayManager::refresh(bool forceFullRefresh, std::function<void()> renderCallback) {
    bool useFullRefresh = forceFullRefresh ||
        (g_rtc.partial_refresh_count >= FULL_REFRESH_INTERVAL);

    if (useFullRefresh) {
        g_rtc.partial_refresh_count = 0;
        _display.setFullWindow();
    } else {
        // Partial update covers the entire screen but uses fast waveform
        _display.setPartialWindow(0, 0, EPD_WIDTH, EPD_HEIGHT);
    }

    // Double-buffer: call renderCallback inside GxEPD2's page loop
    _display.firstPage();
    do {
        renderCallback();
    } while (_display.nextPage());

    if (!useFullRefresh) {
        g_rtc.partial_refresh_count++;
    }

    return useFullRefresh;
}

// ── clearBuffer() ─────────────────────────────────────────────────────────────
void DisplayManager::clearBuffer() {
    _display.fillScreen(GxEPD_WHITE);
}

// ── drawStatusBar() ───────────────────────────────────────────────────────────
void DisplayManager::drawStatusBar() {
    const int16_t BAR_H = ZONE_STATUS_Y1 - ZONE_STATUS_Y0 + 1; // 13 px
    const int16_t ICON_W = 10;
    const int16_t ICON_H = 10;
    const int16_t ICON_Y = ZONE_STATUS_Y0 + (BAR_H - ICON_H) / 2;

    // Bottom border of status bar
    _display.drawFastHLine(0, ZONE_STATUS_Y1 + 1, EPD_WIDTH, GxEPD_BLACK);

    // ── Battery icon (far right) ─────────────────────────────────────────────
    int16_t batX = EPD_WIDTH - ICON_W - 2;
    uint8_t batPct = 100; // TODO: replace with ADC reading when BATTERY_ADC_PIN != -1
    const uint8_t* batIcon = icon_bat_full_10;
    if      (batPct < 10) batIcon = icon_bat_empty_10;
    else if (batPct < 35) batIcon = icon_bat_25_10;
    else if (batPct < 60) batIcon = icon_bat_50_10;
    else if (batPct < 85) batIcon = icon_bat_75_10;
    else                  batIcon = icon_bat_full_10;
    _display.drawBitmap(batX, ICON_Y, batIcon, ICON_W, ICON_H, GxEPD_BLACK);

    // ── WiFi / BLE icon ──────────────────────────────────────────────────────
    // WiFi signal icon (second from right)
    int16_t wifiX = batX - ICON_W - 3;
    // Placeholder: always show strong if WiFi was connected this cycle
    // (ConnectivityLayer sets g_rtc flag — checked here)
    const uint8_t* wifiIcon = icon_wifi_none_10;
    // TODO: set actual RSSI-based icon when WiFi subsystem provides it
    wifiIcon = icon_wifi_strong_10;
    _display.drawBitmap(wifiX, ICON_Y, wifiIcon, ICON_W, ICON_H, GxEPD_BLACK);

    // BLE icon (third from right, only when BLE config active)
    if (g_rtc.ble_config_active) {
        int16_t bleX = wifiX - ICON_W - 3;
        _display.drawBitmap(bleX, ICON_Y, icon_ble_10, ICON_W, ICON_H, GxEPD_BLACK);
    }

    // Notification badge (unread count dot)
    if (g_rtc.notif_count > 0) {
        int16_t bellX = 2;
        _display.drawBitmap(bellX, ICON_Y, icon_bell_10, ICON_W, ICON_H, GxEPD_BLACK);
        // Draw count digit if > 1
        if (g_rtc.notif_count > 1) {
            _display.setFont(nullptr); // tiny 5×7 system font
            _display.setTextColor(GxEPD_BLACK);
            _display.setCursor(bellX + ICON_W, ICON_Y + 2);
            _display.print(g_rtc.notif_count > 9 ? 9 : g_rtc.notif_count);
        }
    }

    // ── Current time (center, small) ─────────────────────────────────────────
    if (g_rtc.ntp_epoch > 0) {
        int64_t epoch = rtc_current_epoch() + g_rtc.utc_offset_s;
        int h = (epoch / 3600) % 24;
        int m = (epoch / 60) % 60;

        char timeBuf[8];
        snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", h, m);

        _display.setFont(nullptr); // 5×7 system font
        _display.setTextColor(GxEPD_BLACK);

        int16_t tx, ty;
        uint16_t tw, th;
        _display.getTextBounds(timeBuf, 0, 0, &tx, &ty, &tw, &th);
        _display.setCursor((EPD_WIDTH - tw) / 2, ZONE_STATUS_Y0 + (BAR_H + th) / 2 - 1);
        _display.print(timeBuf);
    }
}

// ── drawFooter() ─────────────────────────────────────────────────────────────
void DisplayManager::drawFooter(const char* modeName, const char* secondaryInfo) {
    // Top border of footer bar
    _display.drawFastHLine(0, ZONE_FOOTER_Y0 - 1, EPD_WIDTH, GxEPD_BLACK);

    _display.setFont(nullptr); // 5×7 system font
    _display.setTextColor(GxEPD_BLACK);

    // Mode name on left
    if (modeName) {
        _display.setCursor(3, ZONE_FOOTER_Y0 + 8);
        _display.print(modeName);
    }

    // Secondary info on right
    if (secondaryInfo) {
        int16_t tx, ty;
        uint16_t tw, th;
        _display.getTextBounds(secondaryInfo, 0, 0, &tx, &ty, &tw, &th);
        _display.setCursor(EPD_WIDTH - tw - 3, ZONE_FOOTER_Y0 + 8);
        _display.print(secondaryInfo);
    }
}

// ── drawCenteredText() ────────────────────────────────────────────────────────
void DisplayManager::drawCenteredText(const char* text, const GFXfont* font, int16_t yBaseline) {
    _display.setFont(font);
    _display.setTextColor(GxEPD_BLACK);

    int16_t tx, ty;
    uint16_t tw, th;
    _display.getTextBounds(text, 0, 0, &tx, &ty, &tw, &th);
    _display.setCursor((EPD_WIDTH - tw) / 2 - tx, yBaseline);
    _display.print(text);
}

// ── drawWrappedText() ─────────────────────────────────────────────────────────
int16_t DisplayManager::drawWrappedText(const char* text, const GFXfont* font,
                                         int16_t x, int16_t y,
                                         int16_t maxWidth, int16_t lineSpacing) {
    _display.setFont(font);
    _display.setTextColor(GxEPD_BLACK);

    // Font height (ascent + descent)
    int16_t fontH = font ? (font->yAdvance) : 8;
    int16_t curY  = y + fontH;

    // Copy text to scratch buffer for tokenisation
    static char buf[512];
    strncpy(buf, text, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    // Split by spaces, greedy line fill
    char line[128] = "";
    char word[64];
    char* p = buf;

    auto measureLine = [&](const char* s) -> int16_t {
        int16_t tx, ty; uint16_t tw, th;
        _display.getTextBounds(s, 0, 0, &tx, &ty, &tw, &th);
        return (int16_t)tw;
    };

    auto flushLine = [&]() {
        if (line[0]) {
            _display.setCursor(x, curY);
            _display.print(line);
            curY += fontH + lineSpacing;
            line[0] = '\0';
        }
    };

    while (*p) {
        // Extract next word
        int wi = 0;
        while (*p && *p != ' ' && *p != '\n' && wi < 63) word[wi++] = *p++;
        word[wi] = '\0';
        if (*p == ' ' || *p == '\n') p++;

        // Test if adding word exceeds line width
        char test[128];
        snprintf(test, sizeof(test), "%s%s%s", line, line[0] ? " " : "", word);
        if (measureLine(test) > maxWidth && line[0]) {
            flushLine();
            strncpy(line, word, sizeof(line) - 1);
        } else {
            strncpy(line, test, sizeof(line) - 1);
        }

        if (*(p-1) == '\n') flushLine();
    }
    flushLine();

    return curY;
}

// ── drawDivider() ─────────────────────────────────────────────────────────────
void DisplayManager::drawDivider(int16_t y, int16_t xStart, int16_t xEnd) {
    _display.drawFastHLine(xStart, y, xEnd - xStart, GxEPD_BLACK);
}

// ── drawBitmap() ──────────────────────────────────────────────────────────────
void DisplayManager::drawBitmap(int16_t x, int16_t y, const uint8_t* bitmap,
                                 int16_t w, int16_t h) {
    _display.drawBitmap(x, y, bitmap, w, h, GxEPD_BLACK);
}

// ── drawProgressBar() ─────────────────────────────────────────────────────────
void DisplayManager::drawProgressBar(int16_t x, int16_t y, int16_t w, int16_t h,
                                      uint8_t percent) {
    // Outer border
    _display.drawRect(x, y, w, h, GxEPD_BLACK);
    // Fill proportionally
    int16_t fillW = (int16_t)((w - 2) * percent / 100);
    if (fillW > 0) {
        _display.fillRect(x + 1, y + 1, fillW, h - 2, GxEPD_BLACK);
    }
}

// ── getTextBounds() ───────────────────────────────────────────────────────────
void DisplayManager::getTextBounds(const char* str, const GFXfont* font,
                                    int16_t* w, int16_t* h) {
    _display.setFont(font);
    int16_t tx, ty;
    uint16_t tw, th;
    _display.getTextBounds(str, 0, 0, &tx, &ty, &tw, &th);
    if (w) *w = (int16_t)tw;
    if (h) *h = (int16_t)th;
}
