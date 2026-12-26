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
    assert(!sensor_conflict(slots, NULL));
    for (unsigned i = 0; i < SENSOR_SLOTS; ++i) assert(sensor_config_valid(b, &slots[i]));
    assert(sensor_channels(slots[0].type) == 3);
    assert(sensor_channels(slots[1].type) == 2);
    assert(sensor_channels(slots[2].type) == 1);
    slots[1].address = 0x76;
    assert(sensor_conflict(slots, NULL));
    slots[1].enabled = 0;
    assert(!sensor_conflict(slots, NULL));
    slots[2].address = 0x44;
    assert(!sensor_config_valid(b, &slots[2]));
    slots[2].address = 0x5c;
    slots[2].scl = 8;
    assert(!sensor_config_valid(b, &slots[2]));
    slots[2].scl = 10;
    assert(sensor_conflict(slots, NULL));
    slots[2].scl = 9;
    slots[5].pin = 9;
    assert(sensor_conflict(slots, NULL));
    slots[5].pin = 8;
    assert(sensor_conflict(slots, NULL));
    slots[5].pin = 4;
    assert(sensor_conflict(slots, NULL));
    slots[4].enabled = 0;
    assert(!sensor_conflict(slots, NULL));
    slots[0] = slots[5];
    memset(&slots[5], 0, sizeof(slots[5]));
    slots[0].pin = 9;
    assert(sensor_conflict(slots, NULL));
}

static void check_ttgo(void)
{
    const sensor_board_t *classic = sensor_board("ESP32"), *ttgo = &sensor_board_ttgo;
    assert(!strcmp(ttgo->board, classic->board));
    for (unsigned pin = 0; pin < 64; ++pin) {
        bool digital = pin == 21 || pin == 22 || (pin >= 25 && pin <= 27) || pin == 32 || pin == 33;
        bool adc = pin == 32 || pin == 33 || pin == 36 || pin == 39;
        assert(((ttgo->pins >> pin) & 1) == digital);
        assert(((ttgo->adc >> pin) & 1) == adc);
    }

    sensor_config_t slots[SENSOR_SLOTS] = {
        {.type = SENSOR_OUTPUT, .name = "LED", .pin = 4, .enabled = 1, .interval = 1},
        {.type = SENSOR_PIR, .name = "PIR", .pin = 25, .enabled = 1, .interval = 1},
        {.type = SENSOR_ANALOG, .name = "Probe", .pin = 34, .enabled = 1, .interval = 1},
        {.type = SENSOR_SOIL, .name = "Soil", .pin = 39, .enabled = 1, .interval = 1},
        {.type = SENSOR_DIGITAL, .name = "Switch", .pin = 23, .interval = 1},
        {.type = SENSOR_SHT31, .name = "Indoor", .pin = 21, .scl = 18, .address = 0x44,
         .enabled = 1, .interval = 5}
    };
    for (unsigned i = 0; i < SENSOR_SLOTS; ++i) assert(sensor_config_valid(classic, &slots[i]));
    assert(!sensor_conflict(slots, NULL));
    assert(!sensor_disable_unavailable(classic, slots));
    assert(sensor_disable_unavailable(ttgo, slots) == ((1u << 0) | (1u << 2) | (1u << 5)));
    assert(!sensor_disable_unavailable(ttgo, slots));
    assert(slots[1].enabled && slots[3].enabled && !slots[4].enabled);
    assert(slots[0].pin == 4 && !slots[0].enabled && !sensor_config_valid(ttgo, &slots[0]));
    assert(slots[2].pin == 34 && !slots[2].enabled && !sensor_config_valid(ttgo, &slots[2]));
    assert(slots[5].scl == 18 && !slots[5].enabled && !sensor_config_valid(ttgo, &slots[5]));
    slots[5].scl = 22;
    slots[5].enabled = 1;
    assert(sensor_config_valid(ttgo, &slots[5]) && !sensor_conflict(slots, NULL));
}

static void check_oled(void)
{
    const sensor_config_t oled = {.enabled = 1, .pin = 5, .scl = 6, .address = 0x3c};
    sensor_config_t slots[SENSOR_SLOTS] = {0};
    sensor_config_t *m = &slots[SENSOR_SLOTS - 1];
    assert(!sensor_conflict(slots, &oled));
    *m = (sensor_config_t){.enabled = 1, .pin = 5, .scl = 6, .address = 0x76};
    assert(!sensor_conflict(slots, &oled));
    m->address = 0x3c;
    assert(sensor_conflict(slots, &oled));
    m->address = 0x44;
    m->pin = 3;
    m->scl = 4;
    assert(sensor_conflict(slots, &oled));
    assert(!sensor_conflict(slots, NULL));
    m->pin = 6;
    m->scl = 5;
    assert(sensor_conflict(slots, &oled));
    m->scl = m->address = 0;
    assert(sensor_conflict(slots, &oled));
    m->pin = 5;
    assert(sensor_conflict(slots, &oled));
    m->enabled = 0;
    assert(!sensor_conflict(slots, &oled));
}

int main(void)
{
    check_pins();
    check_fields();
    check_bus();
    check_ttgo();
    check_oled();
    puts("Sensor configuration tests passed");
    return 0;
}
