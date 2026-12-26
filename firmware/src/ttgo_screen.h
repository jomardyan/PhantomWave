#pragma once

#include "detector.h"

enum { TTGO_WIDTH = 240, TTGO_HEIGHT = 135, TTGO_ROWS = 15, TTGO_POINTS = 120 };
typedef enum { TTGO_LIVE, TTGO_HEAT, TTGO_STATS, TTGO_PAGES } ttgo_page_t;
typedef enum { TTGO_STA, TTGO_AP, TTGO_JOIN, TTGO_FAILED } ttgo_setup_t;

typedef struct {
    ttgo_page_t page;
    ttgo_setup_t setup;
    char hotspot[33], ip[16];
    char homekit[11]; // Temporary on-device overlay. Empty restores the current page.
    int8_t rssi;
    uint8_t channel;
    bool calibrating;
    uint32_t motions, changes, history_seconds;
    detector_reading_t reading;
    // Two pixels per half-second sample. Missing samples have activity -1.
    int8_t activity[TTGO_POINTS];
    uint8_t bands[TTGO_POINTS][DETECTOR_BANDS];
} ttgo_view_t;

// Draw a strip of TTGO_ROWS rows, starting at y, in native RGB565.
void ttgo_render(const ttgo_view_t *view, unsigned y, uint16_t *pixels);
