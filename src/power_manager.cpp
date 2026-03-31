// =============================================================================
// InkPanel — Power Manager Implementation
// =============================================================================
#include "power_manager.h"
#include "config.h"
#include <Arduino.h>
#include <esp_sleep.h>
#include <driver/rtc_io.h>
#include <esp_wifi.h>
#include <driver/gpio.h>

// ── getWakeReason() ───────────────────────────────────────────────────────────
WakeReason PowerManager::getWakeReason() {
    esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    switch (cause) {
        case ESP_SLEEP_WAKEUP_TIMER:
            return WakeReason::Timer;
        case ESP_SLEEP_WAKEUP_EXT0:
        case ESP_SLEEP_WAKEUP_EXT1:
        case ESP_SLEEP_WAKEUP_GPIO:
            return identifyButtonWake();
        case ESP_SLEEP_WAKEUP_UNDEFINED:
        default:
            return WakeReason::FirstBoot;
    }
}

WakeReason PowerManager::identifyButtonWake() {
    // Both buttons are active-LOW with pull-ups.
    // The one that triggered wake will still be LOW immediately after wake.
    pinMode(BTN_PIN, INPUT_PULLUP);
    delayMicroseconds(100); // Allow pin state to settle

    // GPIO 5 is the primary deep-sleep wake source (EXT0)
    bool buttonPressed = (digitalRead(BTN_PIN) == LOW);

    if (buttonPressed) return WakeReason::ButtonAction;  // Now single button for action
    return WakeReason::Timer;
}

// ── prepareForSleep() ─────────────────────────────────────────────────────────
void PowerManager::prepareForSleep() {
    // Ensure LED is off
    setLed(false);

    // SPI display pins — set to INPUT to prevent current through display
    // (display.powerDown() should already have done this, but belt-and-braces)
    gpio_set_direction((gpio_num_t)EPD_MOSI, GPIO_MODE_INPUT);
    gpio_set_direction((gpio_num_t)EPD_SCK,  GPIO_MODE_INPUT);
    gpio_set_direction((gpio_num_t)EPD_CS,   GPIO_MODE_INPUT);
    gpio_set_direction((gpio_num_t)EPD_DC,   GPIO_MODE_INPUT);

    // E-paper RST — leave HIGH (display expects it, or float)
    gpio_set_direction((gpio_num_t)EPD_RST,  GPIO_MODE_INPUT);

    // Set floating GPIOs to INPUT_PULLDOWN to prevent leakage
    // (Avoid GPIO 2 and 9 — strapping / onboard button)
    const gpio_num_t floatingPins[] = {};
    for (auto pin : floatingPins) {
        gpio_set_direction(pin, GPIO_MODE_INPUT);
        gpio_set_pull_mode(pin, GPIO_PULLDOWN_ONLY);
    }

    // Buttons retain INPUT_PULLUP (needed to detect wake cause on next boot)
    gpio_set_direction((gpio_num_t)BTN_PIN, GPIO_MODE_INPUT);
    gpio_set_pull_mode((gpio_num_t)BTN_PIN, GPIO_PULLUP_ONLY);
}

// ── deepSleep() ───────────────────────────────────────────────────────────────
void PowerManager::deepSleep(uint32_t sleepSeconds, bool enableButtonWake) {
    prepareForSleep();

    // Configure BTN (GPIO 5) as GPIO wakeup (active LOW = button press)
    if (enableButtonWake) {
        gpio_wakeup_enable((gpio_num_t)BTN_PIN, GPIO_INTR_LOW_LEVEL);
        esp_sleep_enable_gpio_wakeup();
    }

    // Configure timer wakeup
    if (sleepSeconds > 0) {
        esp_sleep_enable_timer_wakeup((uint64_t)sleepSeconds * 1000000ULL);
    }

    // Ensure WiFi and BT are off
    esp_wifi_stop();

    esp_deep_sleep_start();
    // Never reached — suppress compiler warning
    while (true) {}
}

// ── watchdogReset() ──────────────────────────────────────────────────────────
void PowerManager::watchdogReset() {
    ESP.restart();
}

// ── setLed() ──────────────────────────────────────────────────────────────────
void PowerManager::setLed(bool on) {
    pinMode(LED_BUILTIN_PIN, OUTPUT);
    digitalWrite(LED_BUILTIN_PIN, on ? HIGH : LOW);
}
