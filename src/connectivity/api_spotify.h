#pragma once
// =============================================================================
// InkPanel — Spotify Web API Client
// OAuth2 PKCE flow. Tokens stored in NVS. Initial auth via companion helper.
// =============================================================================
#include "../rtc_state.h"

class ApiSpotify {
public:
    // Fetch currently playing track. WiFi must be connected.
    // Updates state.spotify and state.last_sync.spotify.
    static bool fetch(RtcState& state);

    // True if Spotify tokens are configured in NVS
    static bool isConfigured();

    // Refresh the access token using the stored refresh token.
    static bool refreshAccessToken();
};
