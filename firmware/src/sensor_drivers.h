#pragma once

#include "esp_err.h"
#include "driver/i2c_master.h"
#include "sensor_config.h"

// The manager validates configs, serializes calls and releases a slot before
// reconfiguring it. Create and release peripheral interrupts on the same core.
// Retry ESP_ERR_NOT_FINISHED on the next worker tick (conversion in progress).
esp_err_t sensor_driver_read(unsigned slot, const sensor_config_t *cfg, float values[3]);
esp_err_t sensor_driver_write(unsigned slot, const sensor_config_t *cfg, bool on);
void sensor_driver_release(unsigned slot);

// The worker has checked the bus pins against all enabled modules. Probe a
// permanent onboard device before claiming the bus for the rest of this boot.
esp_err_t sensor_i2c_attach(const sensor_config_t *cfg, i2c_master_dev_handle_t *device,
                            bool onboard);
