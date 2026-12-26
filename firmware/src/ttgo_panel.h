#pragma once

#include <stdint.h>
#include "esp_err.h"

// One worker owns the original ESP32 T-Display's SPI bus and panel.
esp_err_t ttgo_panel_init(void);

// Turn off GPIO4. Drawing the next full frame restores the backlight.
esp_err_t ttgo_panel_blank(void);

// Draw 1..15 complete 240-pixel rows of native RGB565. The caller can reuse
// pixels on return, even after a timeout. Draw the first frame top to bottom
// to enable the backlight only once the visible 135 rows have been filled.
esp_err_t ttgo_panel_draw(int y, int rows, const uint16_t *pixels);
