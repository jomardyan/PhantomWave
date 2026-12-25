#pragma once

#include "detector.h"
#include "esp_err.h"

typedef struct {
    bool supported, ok, testing;
    uint8_t pin, brightness, heat;
    uint8_t red, green, blue;  // 0..255 color before the user brightness setting
    const char *mode;
} radar_led_status_t;

// Initialize once after NVS. Only the LED task uses the RMT hardware.
void radar_led_init(void);
void radar_led_update(const detector_reading_t *reading);
esp_err_t radar_led_configure(int pin, int brightness);
esp_err_t radar_led_test(void);
radar_led_status_t radar_led_status(void);
