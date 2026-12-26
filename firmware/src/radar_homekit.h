#pragma once

#include "home_events.h"
#include "home_settings.h"

typedef struct {
    bool ready, paired, display, filter, valid, motion, occupied;
    bool alerts, strong, changed, rotate, calibrating;
    int8_t page;
    uint8_t rotate_seconds, strong_threshold;
    char accessory[24];
} radar_homekit_status_t;

void radar_homekit_start(void);
void radar_homekit_update(const home_sample_t *sample);
radar_homekit_status_t radar_homekit_status(void);
bool radar_homekit_set(home_control_id_t control, int value);
int radar_homekit_page(void);
bool radar_homekit_display_on(void);
void radar_homekit_wake(void);
void radar_homekit_show(void);
bool radar_homekit_screen(char text[11]);
bool radar_homekit_reset_pairings(void);
