#pragma once

#include <stdbool.h>
#include <stdint.h>

// Host-testable wire formats. Values in dashboard order (°C, %RH, hPa),
// skipping unavailable channels. Only use the output after a successful decode.
bool sensor_decode_dht(bool dht22, const uint16_t *high_us, unsigned count, float values[3]);
bool sensor_decode_ds18b20(const uint8_t scratch[9], float values[3]);
bool sensor_decode_sht31(const uint8_t data[6], float values[3]);
bool sensor_decode_bosch(bool bme, const uint8_t trim[26], const uint8_t humid[7],
                         const uint8_t data[8], float values[3]);
