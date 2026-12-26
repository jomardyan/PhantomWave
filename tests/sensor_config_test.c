#include "sensor_config.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void check_pins(void)
{
    const struct { const char *name; uint8_t usable, adc, boot, usb, flash, console; } cases[] = {
        {"ESP32", 21, 34, 0, 3, 6, 1},
        {"ESP32-S2", 8, 1, 0, 19, 26, 43},
        {"ESP32-S3", 9, 2, 0, 20, 33, 44},
        {"ESP32-C3", 7, 3, 9, 18, 12, 21},
        {"ESP32-C6", 18, 6, 9, 13, 24, 16}
    };
    assert(!sensor_board("ESP32-H2"));
    for (unsigned i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        const sensor_board_t *b = sensor_board(cases[i].name);
        assert(b);
        sensor_config_t c = {.type = SENSOR_OUTPUT, .name = "Relay_1", .interval = 1, .enabled = 1,
                             .pin = cases[i].usable, .invert = 1};
        assert(sensor_config_valid(b, &c));
        uint8_t reserved[] = {cases[i].boot, cases[i].usb, cases[i].flash, cases[i].console,
                              0, 64, 255};
        for (unsigned j = 0; j < sizeof(reserved); ++j) {
            c.pin = reserved[j];
            assert(!sensor_config_valid(b, &c));
            assert(c.pin >= 64 || !(b->adc & (UINT64_C(1) << c.pin)));
        }
        c.type = SENSOR_ANALOG;
        c.pin = cases[i].adc;
        c.invert = 0;
        assert(sensor_config_valid(b, &c));
        c.type = SENSOR_SOIL;
        assert(sensor_config_valid(b, &c));
    }
    const sensor_board_t *s3 = sensor_board("ESP32-S3");
    assert(!(s3->pins & ((UINT64_C(1) << 38) | (UINT64_C(1) << 48))));
    assert(!(sensor_board("ESP32")->pins & (UINT64_C(1) << 34)));
}

static void check_fields(void)
{
    const sensor_board_t *b = sensor_board("ESP32-S3");
    sensor_config_t c = {.type = SENSOR_DHT22, .name = "Test - 1", .interval = 2,
                         .enabled = 1, .pin = 4};
    assert(sensor_config_valid(b, &c));
#define INVALID(field, value) do { \
    sensor_config_t bad = c; bad.field = value; \
    assert(!sensor_config_valid(b, &bad)); \
} while (0)
    INVALID(type, 0);
    INVALID(type, SENSOR_TYPES);
    INVALID(type, 255);
    INVALID(enabled, 2);
    INVALID(invert, 1);
    INVALID(interval, 1);
    INVALID(interval, 61);
    INVALID(scl, 4);
    INVALID(address, 0x76);
    INVALID(pin, 3);
    c.type = SENSOR_DIGITAL;
    c.invert = 1;
    c.interval = 60;
    assert(sensor_config_valid(b, &c));
    c.type = SENSOR_PIR;
    assert(sensor_config_valid(b, &c));
    c.type = SENSOR_DS18B20;
    c.invert = 0;
    assert(sensor_config_valid(b, &c));
    c.type = SENSOR_ANALOG;
    INVALID(pin, 11);
    INVALID(interval, 0);
    INVALID(name[0], '"');
    INVALID(name[0], 0);
    memset(c.name, 'x', sizeof(c.name));
    assert(!sensor_config_valid(b, &c));
    c.name[SENSOR_NAME_MAX] = 0;
    assert(sensor_config_valid(b, &c));
    strcpy(c.name, "  ");
    assert(!sensor_config_valid(b, &c));
#undef INVALID
}

static void check_bus(void)
{
    const sensor_board_t *b = sensor_board("ESP32-S3");
    sensor_config_t slots[SENSOR_SLOTS] = {
        {.type = SENSOR_BME280, .name = "Climate", .pin = 8, .scl = 9, .address = 0x76,
         .enabled = 1, .interval = 5},
        {.type = SENSOR_BMP280, .name = "Pressure", .pin = 8, .scl = 9, .address = 0x77,
         .enabled = 1, .interval = 5},
        {.type = SENSOR_BH1750, .name = "Light", .pin = 8, .scl = 9, .address = 0x23,
         .enabled = 1, .interval = 5},
        {.type = SENSOR_SHT31, .name = "Indoor", .pin = 8, .scl = 9, .address = 0x44,
         .enabled = 1, .interval = 5},
        {.type = SENSOR_DHT11, .name = "Outdoor", .pin = 4, .enabled = 1, .interval = 2},
        {.type = SENSOR_OUTPUT, .name = "LED", .pin = 5, .enabled = 1, .interval = 1}
    };
    assert(!sensor_conflict(slots));
    for (unsigned i = 0; i < SENSOR_SLOTS; ++i) assert(sensor_config_valid(b, &slots[i]));
    assert(sensor_channels(slots[0].type) == 3);
    assert(sensor_channels(slots[1].type) == 2);
    assert(sensor_channels(slots[2].type) == 1);
    slots[1].address = 0x76;
    assert(sensor_conflict(slots));
    slots[1].enabled = 0;
    assert(!sensor_conflict(slots));
    slots[2].address = 0x44;
    assert(!sensor_config_valid(b, &slots[2]));
    slots[2].address = 0x5c;
    slots[2].scl = 8;
    assert(!sensor_config_valid(b, &slots[2]));
    slots[2].scl = 10;
    assert(sensor_conflict(slots));
    slots[2].scl = 9;
    slots[5].pin = 9;
    assert(sensor_conflict(slots));
    slots[5].pin = 8;
    assert(sensor_conflict(slots));
    slots[5].pin = 4;
    assert(sensor_conflict(slots));
    slots[4].enabled = 0;
    assert(!sensor_conflict(slots));
    slots[0] = slots[5];
    memset(&slots[5], 0, sizeof(slots[5]));
    slots[0].pin = 9;
    assert(sensor_conflict(slots));
}

int main(void)
{
    check_pins();
    check_fields();
    check_bus();
    puts("Sensor configuration tests passed");
    return 0;
}
