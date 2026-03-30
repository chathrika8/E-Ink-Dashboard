#pragma once
#include "mode_base.h"

class ModeSystem : public ModeBase {
public:
    void    render(RtcState& state) override;
    void    fetchData(RtcState& state) override;
    bool    isRefreshDue(const RtcState& state) const override;
    uint32_t sleepIntervalSeconds(const RtcState& state) const override;
    const char* name() const override { return "System"; }
    bool    requiresWiFi() const override { return false; }

    // Battery ADC reading (millivolts); returns 0 if ADC not configured
    static uint32_t readBatteryMv();
    static uint8_t  batteryPercent(uint32_t mv);
};
