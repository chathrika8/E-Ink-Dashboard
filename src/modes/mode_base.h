#pragma once
// =============================================================================
// InkPanel — Abstract Mode Base
// Each display mode inherits from ModeBase and implements render() + refresh().
// =============================================================================
#include "../rtc_state.h"

class ModeBase {
public:
    virtual ~ModeBase() = default;

    // Render the full content zone to the display buffer.
    // display.begin() has already been called; status bar and footer are drawn
    // by DisplayManager::refresh() — modes only draw the content zone.
    virtual void render(RtcState& state) = 0;

    // Fetch / update data from external sources.
    // Called only when isRefreshDue() returns true.
    // WiFi is connected before this is called; caller disconnects after.
    virtual void fetchData(RtcState& state) = 0;

    // Return true if cached data is stale and fetchData() should run.
    virtual bool isRefreshDue(const RtcState& state) const = 0;

    // Return the deep-sleep duration (seconds) until the next required wake.
    virtual uint32_t sleepIntervalSeconds(const RtcState& state) const = 0;

    // Human-readable mode name shown in the footer (≤12 chars)
    virtual const char* name() const = 0;

    // Return true if this mode needs WiFi connectivity during fetchData()
    virtual bool requiresWiFi() const { return false; }
};
