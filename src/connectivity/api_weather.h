#pragma once
// =============================================================================
// InkPanel — OpenWeatherMap API Client
// Fetches current conditions and 3-day forecast. Stores in WeatherCache.
// =============================================================================
#include "../rtc_state.h"

class ApiWeather {
public:
    // Fetch current weather + 3-day forecast. WiFi must be connected.
    // Updates state.weather and state.last_sync.weather on success.
    static bool fetch(RtcState& state);

    // Returns true if OWM API key is configured in NVS
    static bool isConfigured();
};
