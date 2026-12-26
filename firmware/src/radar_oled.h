#pragma once

#include "oled_screen.h"
#include "sensor_config.h"

// Only the module worker owns the panel and its shared I2C bus.
const sensor_config_t *radar_oled_init(const sensor_config_t slots[SENSOR_SLOTS]);
unsigned radar_oled_refresh(void);
void radar_oled_snapshot(oled_view_t *view);
