#include "sensor_config.h"

#include <string.h>

#define PIN(n) (UINT64_C(1) << (n))
#define RANGE(a, b) (PIN((b) + 1) - PIN(a))

// Conservative development-board choices. Exclude strapping, flash/PSRAM,
// USB, console and radar LED pins. ADC1 is independent of the Wi-Fi radio.
// On classic ESP32 GPIO34-39 are input-only, so only expose them for ADC.
static const sensor_board_t boards[] = {
    {"ESP32", PIN(4) | RANGE(18,19) | RANGE(21,23) | RANGE(25,27) | RANGE(32,33),
              RANGE(32,36) | PIN(39)},
    {"ESP32-S2", RANGE(1,17) | PIN(21) | RANGE(33,38), RANGE(1,10)},
    {"ESP32-S3", RANGE(1,2) | RANGE(4,18) | PIN(21) | PIN(47), RANGE(1,2) | RANGE(4,10)},
    {"ESP32-C3", PIN(1) | RANGE(3,7) | PIN(10), PIN(1) | RANGE(3,4)},
    {"ESP32-C6", RANGE(1,3) | RANGE(6,7) | RANGE(18,23), RANGE(1,3) | PIN(6)}
};

// TTGO T-Display v1.1 uses GPIO4/5/16/18/19/23 for the TFT, GPIO0/35
// for buttons and GPIO14/34 for battery sensing. Keep only the standard
// ESP32 choices also available on the headers of this board.
const sensor_board_t sensor_board_ttgo = {
    "ESP32", RANGE(21,22) | RANGE(25,27) | RANGE(32,33),
    RANGE(32,33) | PIN(36) | PIN(39)
};

const sensor_board_t *sensor_board(const char *board)
{
    for (unsigned i = 0; i < sizeof(boards) / sizeof(*boards); ++i)
        if (!strcmp(board, boards[i].board)) return &boards[i];
    return NULL;
}

const char *const sensor_names[SENSOR_TYPES] = {
    "", "bme280", "bmp280", "sht31", "bh1750", "dht11", "dht22", "ds18b20",
    "pir", "digital", "analog", "soil", "output"
};

unsigned sensor_channels(unsigned type)
{
    switch (type) {
    case SENSOR_BME280: return 3;
    case SENSOR_BMP280:
    case SENSOR_SHT31:
    case SENSOR_DHT11:
    case SENSOR_DHT22: return 2;
    default: return 1;
    }
}

static bool supported_pin(uint64_t mask, unsigned pin)
{
    return pin < 64 && (mask & PIN(pin));
}

bool sensor_config_valid(const sensor_board_t *board, const sensor_config_t *c)
{
    static const char allowed[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-";
    if (!board || !c->type || c->type >= SENSOR_TYPES || c->enabled > 1 || c->invert > 1 ||
        !memchr(c->name, 0, sizeof(c->name)) || !c->name[strspn(c->name, " ")] ||
        c->name[strspn(c->name, allowed)]) return false;
    if (c->invert && c->type != SENSOR_PIR && c->type != SENSOR_DIGITAL &&
        c->type != SENSOR_OUTPUT) return false;
    bool dht = c->type == SENSOR_DHT11 || c->type == SENSOR_DHT22;
    if (c->interval < (dht ? 2 : 1) || c->interval > 60) return false;

    bool analog = c->type == SENSOR_ANALOG || c->type == SENSOR_SOIL;
    if (!supported_pin(analog ? board->adc : board->pins, c->pin)) return false;
    if (c->scl && (!supported_pin(board->pins, c->scl) || c->scl == c->pin)) return false;
    switch (c->type) {
    case SENSOR_BME280:
    case SENSOR_BMP280: return c->scl && (c->address == 0x76 || c->address == 0x77);
    case SENSOR_SHT31: return c->scl && (c->address == 0x44 || c->address == 0x45);
    case SENSOR_BH1750: return c->scl && (c->address == 0x23 || c->address == 0x5c);
    default: return !c->scl && !c->address;
    }
}

unsigned sensor_disable_unavailable(const sensor_board_t *board, sensor_config_t slots[SENSOR_SLOTS])
{
    unsigned disabled = 0;
    for (unsigned i = 0; i < SENSOR_SLOTS; ++i) {
        if (slots[i].enabled && !sensor_config_valid(board, &slots[i])) {
            slots[i].enabled = 0;
            disabled |= 1u << i;
        }
    }
    return disabled;
}

const char *sensor_conflict(const sensor_config_t slots[SENSOR_SLOTS],
                            const sensor_config_t *onboard)
{
    // Include a fixed peripheral in validation without storing it in a user slot.
    for (unsigned i = 0; i < SENSOR_SLOTS + (onboard != NULL); ++i) {
        const sensor_config_t *a = i == SENSOR_SLOTS ? onboard : &slots[i];
        if (!a->enabled) continue;
        for (unsigned j = 0; j < i; ++j) {
            const sensor_config_t *b = &slots[j];
            if (!b->enabled) continue;
            if (a->scl && b->scl) {
                if (a->pin != b->pin || a->scl != b->scl)
                    return "Use the same SDA and SCL for all enabled I2C modules";
                if (a->address == b->address) return "I2C address already in use";
            } else if (a->pin == b->pin || a->pin == b->scl || a->scl == b->pin) {
                return "GPIO already in use";
            }
        }
    }
    return NULL;
}
