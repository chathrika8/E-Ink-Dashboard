#pragma once
// =============================================================================
// InkPanel — AHT10 Temperature & Humidity Sensor
// I2C interface on GPIO 20 (SDA) / GPIO 21 (SCL).
// The sensor is initialised once per wake cycle and powered from the always-on
// 3.3 V rail, so no warm-up delay is needed between deep-sleep cycles.
// =============================================================================
#include "../rtc_state.h"

class Aht10Sensor {
public:
    // Initialise I2C bus and AHT10. Returns false if sensor not detected.
    static bool begin();

    // Read temperature and humidity. Returns false on timeout / CRC failure.
    // On success, updates state.sensor and returns true.
    static bool read(RtcState& state);

    // Release I2C bus (call before deep sleep to avoid pin leakage)
    static void end();
};
