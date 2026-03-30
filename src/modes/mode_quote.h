#pragma once
#include "mode_base.h"

class ModeQuote : public ModeBase {
public:
    void    render(RtcState& state) override;
    void    fetchData(RtcState& state) override;
    bool    isRefreshDue(const RtcState& state) const override;
    uint32_t sleepIntervalSeconds(const RtcState& state) const override;
    const char* name() const override { return "Quote"; }
    bool    requiresWiFi() const override { return false; } // LittleFS first

    // Called by BTN_ACTION handler to skip to next quote without WiFi wake
    static void advanceQuote(RtcState& state);

private:
    static bool loadQuoteFromFS(RtcState& state, uint16_t index,
                                char* textBuf, size_t textLen,
                                char* authorBuf, size_t authorLen);
};
