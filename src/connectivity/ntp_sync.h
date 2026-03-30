#pragma once
// =============================================================================
// InkPanel — NTP Time Sync
// Returns Unix epoch from NTP server. Caller stores in RTC memory.
// =============================================================================
#include <stdint.h>

class NtpSync {
public:
    // Perform NTP sync. Returns epoch (seconds since 1970) or 0 on failure.
    // WiFi must be connected before calling.
    static int64_t syncTime(const char* server = nullptr);
};
