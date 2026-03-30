#pragma once
// =============================================================================
// InkPanel — Google Calendar API Client
// OAuth2 with refresh-token auto-renewal. Tokens stored in NVS.
// Initial token acquisition requires the companion helper script.
// =============================================================================
#include "../rtc_state.h"

class ApiCalendar {
public:
    // Fetch next GCAL_MAX_EVENTS from the primary calendar.
    // Automatically refreshes access token if expired.
    // WiFi must be connected.
    static bool fetch(RtcState& state);

    // True if refresh token is present in NVS
    static bool isConfigured();

    // Refresh the access token using the stored refresh token.
    // Returns true on success. Called internally by fetch().
    static bool refreshAccessToken();
};
