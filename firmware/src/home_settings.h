#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    HOME_DISPLAY, HOME_FILTER, HOME_ALERTS, HOME_CALIBRATE,
    HOME_ROTATE, HOME_PAGE, HOME_INTERVAL, HOME_THRESHOLD, HOME_READONLY
} home_control_id_t;

typedef struct {
    bool display, filter, alerts, rotate;
    int8_t page, fixed_page;  // -1 when the hardware has no selectable pages
    uint8_t rotate_seconds, strong_threshold;
    uint64_t next_page_ms;
} home_settings_t;

// The same eight digits, grouped separately for the SDK and the device screen.
void home_format_setup_code(uint32_t number, char hap[11], char display[10]);
home_settings_t home_settings_load(bool pages, uint8_t old_options, uint32_t saved);
uint32_t home_settings_pack(const home_settings_t *cfg);
bool home_settings_set(home_settings_t *cfg, home_control_id_t control, int value, uint64_t now_ms);
void home_settings_tick(home_settings_t *cfg, bool available, uint64_t now_ms);
