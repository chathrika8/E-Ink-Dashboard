// =============================================================================
// InkPanel — AHT10 Sensor Implementation
// Uses Adafruit AHTX0 library (supports AHT10, AHT20, AHT21 transparently).
// =============================================================================
#include "aht10.h"
#include "../config.h"
#include <Adafruit_AHTX0.h>
#include <Wire.h>
#include <Arduino.h>

static Adafruit_AHTX0 s_aht;
static bool            s_begun = false;

bool Aht10Sensor::begin() {
    if (s_begun) return true;

    // Initialise I2C on the dedicated pins at 400 kHz
    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, I2C_FREQ_HZ);

    if (!s_aht.begin(&Wire, 0, AHT10_I2C_ADDR)) {
#ifdef INKPANEL_DEBUG
        Serial.println("[AHT10] Sensor not found at 0x38 — check wiring");
#endif
        Wire.end();
        return false;
    }

    s_begun = true;
    return true;
}

bool Aht10Sensor::read(RtcState& state) {
    if (!s_begun && !begin()) {
        state.sensor.valid = false;
        return false;
    }

    sensors_event_t humEvt, tempEvt;
    if (!s_aht.getEvent(&humEvt, &tempEvt)) {
#ifdef INKPANEL_DEBUG
        Serial.println("[AHT10] getEvent failed");
#endif
        state.sensor.valid = false;
        return false;
    }

    // Sanity-check: AHT10 range is -40..+85 °C, 0..100 %RH
    float t = tempEvt.temperature;
    float h = humEvt.relative_humidity;

    if (t < -40.0f || t > 85.0f || h < 0.0f || h > 100.0f) {
#ifdef INKPANEL_DEBUG
        Serial.printf("[AHT10] Out-of-range: T=%.2f H=%.2f\n", t, h);
#endif
        state.sensor.valid = false;
        return false;
    }

    // Store as fixed-point integers to avoid floats in RTC memory
    state.sensor.temp_c_x100   = (int16_t)(t * 100.0f);
    state.sensor.humidity_x100 = (uint16_t)(h * 100.0f);
    state.sensor.valid         = true;

#ifdef INKPANEL_DEBUG
    Serial.printf("[AHT10] T=%.2f°C  H=%.2f%%\n", t, h);
#endif

    return true;
}

void Aht10Sensor::end() {
    if (!s_begun) return;
    Wire.end();
    // Float I2C pins to prevent leakage during deep sleep
    pinMode(I2C_SDA_PIN, INPUT);
    pinMode(I2C_SCL_PIN, INPUT);
    s_begun = false;
}
