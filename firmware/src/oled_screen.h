#pragma once

#include "detector.h"

#define OLED_WIDTH 72
#define OLED_PAGES 5

// Each byte holds eight vertical pixels, with its top pixel in bit zero.
typedef struct {
    uint8_t page[OLED_PAGES][OLED_WIDTH];
} oled_frame_t;

typedef struct {
    detector_reading_t reading;
    int8_t rssi;
    char ip[16];
    char homekit[11]; // Temporary on-device overlay, empty for normal operation.
    bool calibrating;
} oled_view_t;

void oled_render(oled_frame_t *frame, const oled_view_t *view,
                 const char *hotspot, const char *setup_state);
