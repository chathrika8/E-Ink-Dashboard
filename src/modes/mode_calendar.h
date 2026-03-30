#pragma once
#include "mode_base.h"

class ModeCalendar : public ModeBase {
public:
    void    render(RtcState& state) override;
    void    fetchData(RtcState& state) override;
    bool    isRefreshDue(const RtcState& state) const override;
    uint32_t sleepIntervalSeconds(const RtcState& state) const override;
    const char* name() const override { return "Calendar"; }
    bool    requiresWiFi() const override { return true; }
};
