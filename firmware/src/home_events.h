#pragma once

#include <stdbool.h>
#include <stdint.h>

// All timestamps use the board's monotonic clock in milliseconds. Hold is in seconds.
typedef struct {
    bool linked, valid, motion, alert;
    uint8_t hold, slot;
    uint32_t serial;
    uint64_t at, gesture_until;
    uint8_t activity, quality, channel;
    int8_t rssi;
    uint16_t rate;
    uint32_t motions, changes;
    bool changed, calibrating;
} home_sample_t;

// Zero-initialize once for each publisher. The first paired sample is a baseline.
typedef struct {
    bool prev_paired, prev_filter;
    uint32_t seen;
    uint64_t last_motion;
    bool held;
    uint8_t prev_threshold;
    bool strong_held;
    uint64_t last_strong;
} home_events_t;

typedef struct {
    bool valid, motion, occupied, strong, changed;
    uint8_t gesture; // One-shot button number 1–3, or zero.
} home_output_t;

home_output_t home_events_step(home_events_t *state, const home_sample_t *sample,
                               uint64_t now, bool paired, bool filter,
                               bool alerts, uint8_t strong_threshold);
