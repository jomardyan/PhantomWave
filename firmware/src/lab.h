#pragma once
#include "detector.h"

#define MICRO_CAPACITY 32
typedef struct {
    uint64_t at;
    int16_t value;
} micro_sample_t;
typedef struct {
    uint8_t fingerprint[DETECTOR_BANDS];
    micro_sample_t samples[MICRO_CAPACITY];
    unsigned next, count;
} spectrum_t;

typedef struct {
    uint64_t start, last, finish;
    uint32_t round, remaining_ms, over_ms, energy;
    uint16_t score;
    uint8_t level, threshold, peak, hits;
    bool active;
    const char *phase;
} stealth_t;

void lab_sample(spectrum_t *spect, const detector_t *d, uint64_t now);
bool stealth_start(stealth_t *g, const detector_reading_t *r, int level, uint64_t now);
void stealth_stop(stealth_t *g, const char *phase, uint64_t now);
void stealth_tick(stealth_t *g, const detector_reading_t *r, uint64_t now, bool fresh);
