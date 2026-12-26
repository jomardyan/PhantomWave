#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SENSOR_SLOTS 6
#define SENSOR_NAME_MAX 24

// These numbers and the byte-only record layout are persisted in NVS.
enum {
    SENSOR_NONE, SENSOR_BME280, SENSOR_BMP280, SENSOR_SHT31, SENSOR_BH1750,
    SENSOR_DHT11, SENSOR_DHT22, SENSOR_DS18B20, SENSOR_PIR, SENSOR_DIGITAL,
    SENSOR_ANALOG, SENSOR_SOIL, SENSOR_OUTPUT, SENSOR_TYPES
};

typedef struct {
    uint8_t type, pin, scl, address, interval, enabled, invert;
    char name[SENSOR_NAME_MAX + 1];
} sensor_config_t;

typedef struct {
    const char *board;
    uint64_t pins, adc;
} sensor_board_t;

extern const char *const sensor_names[SENSOR_TYPES];
extern const sensor_board_t sensor_board_ttgo;
const sensor_board_t *sensor_board(const char *board);
unsigned sensor_channels(unsigned type);
bool sensor_config_valid(const sensor_board_t *board, const sensor_config_t *cfg);
// Apply a narrower board profile to validated slots. Return a mask of disabled slots.
unsigned sensor_disable_unavailable(const sensor_board_t *board, sensor_config_t slots[SENSOR_SLOTS]);
// Check the full validated set, both after loading and before persisting.
const char *sensor_conflict(const sensor_config_t slots[SENSOR_SLOTS],
                            const sensor_config_t *onboard);
