#pragma once
#include "mode_base.h"

class ModeNotifications : public ModeBase {
public:
    void    render(RtcState& state) override;
    void    fetchData(RtcState& state) override;
    bool    isRefreshDue(const RtcState& state) const override;
    uint32_t sleepIntervalSeconds(const RtcState& state) const override;
    const char* name() const override { return "Inbox"; }
    bool    requiresWiFi() const override { return false; }

    // Called when BTN_ACTION is pressed — dismisses the top notification
    static void dismissTop(RtcState& state);
};
