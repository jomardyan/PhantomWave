#include "sensor_decode.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

static void dht_pulses(uint16_t highs[43], const uint8_t bytes[5])
{
    highs[0] = 30;
    highs[1] = 80;
    for (unsigned i = 0; i < 40; ++i)
        highs[i + 2] = bytes[i / 8] & (0x80 >> (i % 8)) ? 70 : 26;
    highs[42] = 300;
}

static void dht(void)
{
    uint16_t highs[43];
    float values[3];
    const uint8_t dht11[] = {55, 0, 24, 5, 84};
    dht_pulses(highs, dht11);
    assert(sensor_decode_dht(false, highs, 42, values));
    assert(values[0] == 24.5f && values[1] == 55);
    const uint8_t freezing[] = {55, 0, 3, 0x85, 191};
    dht_pulses(highs, freezing);
    assert(sensor_decode_dht(false, highs, 42, values) && values[0] == -3.5f);
    const uint8_t dht22[] = {2, 0x26, 0x80, 0x65, 0x0d};
    dht_pulses(highs, dht22);
    assert(sensor_decode_dht(true, highs, 43, values));
    assert(sensor_decode_dht(true, highs + 1, 41, values));
    assert(fabs(values[0] + 10.1) < 0.01 && values[1] == 55);
    assert(!sensor_decode_dht(true, highs, 41, values));
    highs[41] = 26;
    assert(!sensor_decode_dht(true, highs, 42, values));
    highs[41] = 46;
    assert(!sensor_decode_dht(true, highs, 42, values));
}

static void checksums(void)
{
    float values[3];
    uint8_t ds[] = {0x5e, 0xff, 0x4b, 0x46, 0x7f, 0xff, 0x0c, 0x10, 0x6a};
    assert(sensor_decode_ds18b20(ds, values) && values[0] == -10.125f);
    ds[4] = 0x1f;
    assert(!sensor_decode_ds18b20(ds, values));
    ds[8] = 0xfa;
    assert(sensor_decode_ds18b20(ds, values) && values[0] == -10.5f);
    uint8_t shorted[9] = {0};
    assert(!sensor_decode_ds18b20(shorted, values));

    uint8_t sht[] = {0x66, 0x66, 0x93, 0x80, 0x00, 0xa2};
    assert(sensor_decode_sht31(sht, values));
    assert(fabs(values[0] - 25) < 0.01 && fabs(values[1] - 50) < 0.01);
    sht[5]++;
    assert(!sensor_decode_sht31(sht, values));
    sht[5]--;
    sht[0]++;
    assert(!sensor_decode_sht31(sht, values));
}

static void bosch(void)
{
    // BMP280 example vector, plus synthetic humidity coefficients for BME.
    uint8_t trim[] = {0x70,0x6b,0x43,0x67,0x18,0xfc,0x7d,0x8e,0x43,0xd6,0xd0,0x0b,
                      0x27,0x0b,0x8c,0x00,0xf9,0xff,0x8c,0x3c,0xf8,0xc6,0x70,0x17,0,75};
    uint8_t humid[] = {0x6a,0x01,0,0x14,0x22,3,30};
    uint8_t raw[] = {0x65,0x5a,0xc0,0x7e,0xed,0,0x75,0x30};
    float values[3];
    assert(sensor_decode_bosch(false, trim, NULL, raw, values));
    assert(fabs(values[0] - 25.08) < 0.01 && fabs(values[1] - 1006.53) < 0.01);
    assert(sensor_decode_bosch(true, trim, humid, raw, values));
    assert(fabs(values[1] - 51.80) < 0.01 && fabs(values[2] - 1006.53) < 0.01);
    raw[6] = 0;
    assert(sensor_decode_bosch(true, trim, humid, raw, values) && values[1] == 0);
    raw[6] = 0x80;
    raw[7] = 0;
    assert(!sensor_decode_bosch(true, trim, humid, raw, values));
    trim[6] = trim[7] = 0;
    assert(!sensor_decode_bosch(false, trim, NULL, raw, values));
}

int main(void)
{
    dht();
    checksums();
    bosch();
    puts("Sensor decoder tests passed");
    return 0;
}
