#include "sensor_decode.h"

static unsigned be16(const uint8_t *p)
{
    return p[0] * 256u + p[1];
}

static unsigned le16(const uint8_t *p)
{
    return p[1] * 256u + p[0];
}

bool sensor_decode_dht(bool dht22, const uint16_t *high_us, unsigned count, float values[3])
{
    // RMT may include the initial high after releasing DATA or a final idle
    // marker. Require the 80 us acknowledgement and exactly 40 data bits.
    if (count && high_us[count - 1] >= 200) --count;
    if (count != 41 && count != 42) return false;
    const uint16_t *ack = high_us + (count - 41);
    if (*ack < 55 || *ack > 105) return false;
    uint8_t bytes[5] = {0};
    for (unsigned i = 0; i < 40; ++i) {
        unsigned width = ack[i + 1];
        if (width < 10 || width > 95 || (width > 42 && width < 50)) return false;
        bytes[i / 8] = (bytes[i / 8] << 1) | (width >= 50);
    }
    if ((uint8_t)(bytes[0] + bytes[1] + bytes[2] + bytes[3]) != bytes[4]) return false;
    if (dht22) {
        values[0] = (be16(bytes + 2) & 0x7fff) * (bytes[2] & 0x80 ? -0.1f : 0.1f);
        values[1] = be16(bytes) * 0.1f;
    } else {
        if (bytes[1] > 9 || (bytes[3] & 0x7f) > 9) return false;
        int whole = bytes[3] & 0x80 ? -1 - bytes[2] : bytes[2];
        values[0] = whole + (bytes[3] & 0x7f) * 0.1f;
        values[1] = bytes[0] + bytes[1] * 0.1f;
    }
    return values[0] >= -40 && values[0] <= 80 && values[1] <= 100;
}

bool sensor_decode_ds18b20(const uint8_t scratch[9], float values[3])
{
    uint8_t crc = 0;
    for (unsigned i = 0; i < 8; ++i) {
        crc ^= scratch[i];
        for (unsigned j = 0; j < 8; ++j)
            crc = (crc >> 1) ^ ((crc & 1) ? 0x8c : 0);
    }
    // A short to ground also gives a valid CRC. Verify configuration bits.
    if (crc != scratch[8] || (scratch[4] & 0x9f) != 0x1f) return false;
    unsigned unused = 3 - ((scratch[4] >> 5) & 3);
    int16_t raw = (int16_t)(le16(scratch) & (0xffffu << unused));
    values[0] = raw / 16.0f;
    return values[0] >= -55 && values[0] <= 125;
}

bool sensor_decode_sht31(const uint8_t data[6], float values[3])
{
    for (unsigned i = 0; i <= 3; i += 3) {
        uint8_t crc = 0xff;
        for (unsigned j = i; j < i + 2; ++j) {
            crc ^= data[j];
            for (unsigned k = 0; k < 8; ++k)
                crc = (crc << 1) ^ ((crc & 0x80) ? 0x31 : 0);
        }
        if (crc != data[i + 2]) return false;
    }
    values[0] = -45.0f + 175.0f * be16(data) / 65535.0f;
    values[1] = 100.0f * be16(data + 3) / 65535.0f;
    return true;
}

// Bosch BME280 datasheet §§4.2 and 8.1. The BMP280 shares the temperature
// and pressure equations. Raw measurements are big-endian, trim is little-
// endian with signed coefficients except T1, P1, H1 and H3.
bool sensor_decode_bosch(bool bme, const uint8_t trim[26], const uint8_t humid[7],
                         const uint8_t data[8], float values[3])
{
    unsigned raw_p = be16(data) * 16 + (data[2] >> 4);
    unsigned raw_t = be16(data + 3) * 16 + (data[5] >> 4);
    if (raw_t == 0x80000 || raw_p == 0x80000 || !le16(trim) || !le16(trim + 6)) return false;

    float dt = raw_t / 16.0f - le16(trim);
    float fine = dt / 1024.0f * (int16_t)le16(trim + 2)
               + (dt / 8192.0f) * (dt / 8192.0f) * (int16_t)le16(trim + 4);
    values[0] = fine / 5120.0f;
    if (values[0] < -40 || values[0] > 85) return false;

    int16_t p[10] = {0};
    for (unsigned n = 2; n <= 9; ++n) p[n] = (int16_t)le16(trim + 4 + 2*n);
    float x = fine / 2 - 64000;
    float offset = p[4] * 65536.0f + x * (p[5] / 2.0f + x * p[6] / 131072.0f);
    float gain = le16(trim + 6) * (1 + x / 524288.0f * (p[2] + x * p[3] / 524288.0f) / 32768.0f);
    if (gain <= 0) return false;
    float pa = (1048576.0f - raw_p - offset / 4096.0f) * 6250.0f / gain;
    pa += (p[7] + pa * (p[8] / 32768.0f + pa * p[9] / 2147483648.0f)) / 16;
    if (!(pa >= 30000 && pa <= 110000)) return false;
    values[bme ? 2 : 1] = pa / 100;

    if (bme) {
        if (be16(data + 6) == 0x8000 || !le16(humid)) return false;
        // H4 and H5 are signed 12-bit quantities sharing the byte at 0xe5.
        int h4 = (int8_t)humid[3] * 16 + (humid[4] & 15);
        int h5 = (int8_t)humid[5] * 16 + (humid[4] >> 4);
        float delta = fine - 76800;
        float z = delta / 67108864.0f;
        float rh = be16(data + 6) - 64.0f * h4 - delta * h5 / 16384.0f;
        rh *= (int16_t)le16(humid) / 65536.0f * (1 + (int8_t)humid[6] * z * (1 + humid[2] * z));
        rh *= 1 - trim[25] * rh / 524288.0f;
        values[1] = rh < 0 ? 0 : rh > 100 ? 100 : rh;
    }
    return true;
}
