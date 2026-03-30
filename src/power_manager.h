#pragma once
// =============================================================================
// InkPanel — Power Manager
// Deep sleep configuration, wakeup cause analysis, pre-sleep GPIO teardown.
// =============================================================================
#include <esp_sleep.h>
#include <stdint.h>

// Identifies which input caused the device to wake
enum class WakeReason {
    FirstBoot,       // RESET_REASON_POWERON or undefined
    Timer,           // RTC timer (periodic refresh)
    ButtonMode,      // BTN_MODE GPIO interrupt
    ButtonAction,    // BTN_ACTION GPIO interrupt
    WatchdogReset,   // Software WDT / brownout
};

class PowerManager {
public:
    // Read the ESP IDF wakeup cause and return a WakeReason
    static WakeReason getWakeReason();

    // Configure deep sleep sources and enter sleep.
    // sleepSeconds — RTC timer duration (0 = indefinite, wake on button only)
    // enableButtonWake — also register GPIO5 as ext0 wakeup source
    [[noreturn]] static void deepSleep(uint32_t sleepSeconds,
                                        bool enableButtonWake = true);

    // Disable all non-essential peripherals before sleep to minimise leakage.
    // Call this right before deepSleep().
    static void prepareForSleep();

    // Read GPIO state to determine which button triggered the wake
    // (call immediately on boot before GPIOs are reconfigured)
    static WakeReason identifyButtonWake();

    // Software watchdog: if called once, must be cleared within maxMs,
    // otherwise triggers a safe restart.
    static void watchdogReset();

    // Turn built-in LED on/off
    static void setLed(bool on);
};
