#pragma once

#include "esp_err.h"
#include "sensor_config.h"
#include <stddef.h>

void sensors_init(void);

// Called only by the serialized HTTP server task. Slots are zero-based here.
size_t sensors_json(char *buf, size_t capacity, uint32_t session);
esp_err_t sensors_set(unsigned slot, const sensor_config_t *cfg, const char **error);
esp_err_t sensors_write(unsigned slot, bool on, const char **error);
