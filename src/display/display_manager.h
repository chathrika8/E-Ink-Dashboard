#pragma once
// =============================================================================
// InkPanel — Display Manager
// Wraps GxEPD2 with full/partial refresh logic, zone management, and
// the shared status bar + footer drawn on every screen update.
// =============================================================================

#include <GxEPD2_BW.h>
#include <Adafruit_GFX.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeMonoBold9pt7b.h>
#include <Fonts/FreeMonoBold12pt7b.h>
#include <Fonts/FreeMonoBold18pt7b.h>
#include <Fonts/FreeSerif9pt7b.h>

#include "../config.h"
#include "../rtc_state.h"
#include "icons.h"

// GxEPD2 display type — SSD1680 2.13" B/W
using DisplayType = GxEPD2_BW<GxEPD2_213_BN, GxEPD2_213_BN::HEIGHT>;

class DisplayManager {
public:
    // Singleton access
    static DisplayManager& instance();

    // Initialise SPI and display (call once per wake cycle)
    void begin();

    // Power down display and SPI for deep sleep
    void powerDown();

    // Determine whether to use full or partial refresh this cycle,
    // then call the render callback to fill the buffer.
    // Returns true if full refresh was used.
    bool refresh(bool forceFullRefresh, std::function<void()> renderCallback);

    // ── Drawing primitives for mode renderers ────────────────────────────────

    // Clear the internal frame buffer to white
    void clearBuffer();

    // Draw status bar (battery icon, WiFi/BLE indicators, time)
    // Called automatically by refresh() — modes do NOT need to call this.
    void drawStatusBar();

    // Draw footer bar (mode name, secondary info)
    void drawFooter(const char* modeName, const char* secondaryInfo = nullptr);

    // Draw a centered string in the content zone (y = ZONE_CONTENT_Y0..Y1)
    void drawCenteredText(const char* text, const GFXfont* font, int16_t yBaseline);

    // Draw word-wrapped text in a rectangle; returns y position after last line
    int16_t drawWrappedText(const char* text, const GFXfont* font,
                            int16_t x, int16_t y, int16_t maxWidth, int16_t lineSpacing = 2);

    // Draw a horizontal divider line across the content zone
    void drawDivider(int16_t y, int16_t xStart = 0, int16_t xEnd = EPD_WIDTH);

    // Draw a bitmap (PROGMEM) at (x, y)
    void drawBitmap(int16_t x, int16_t y, const uint8_t* bitmap,
                    int16_t w, int16_t h);

    // Draw a progress bar (e.g. Spotify)
    void drawProgressBar(int16_t x, int16_t y, int16_t w, int16_t h,
                         uint8_t percent);

    // Access underlying GxEPD2 display for advanced drawing
    DisplayType& raw() { return _display; }

    // Text measurement helpers
    void getTextBounds(const char* str, const GFXfont* font,
                       int16_t* w, int16_t* h);

private:
    DisplayManager();
    ~DisplayManager() = default;
    DisplayManager(const DisplayManager&) = delete;
    DisplayManager& operator=(const DisplayManager&) = delete;

    // GxEPD2 display object (uses FSPI)
    SPIClass        _spi;
    DisplayType     _display;

    bool            _initialised;
};

// Convenience accessor
inline DisplayManager& Display() { return DisplayManager::instance(); }
