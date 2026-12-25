#pragma once

#include "detector.h"

#define PATTERN_CAPTURE_MS 8000u
#define PATTERN_CAPACITY 6
#define PATTERN_MIN_EXAMPLES 3
#define PATTERN_FEATURES 16

typedef enum {
    PATTERN_UNKNOWN = 0, PATTERN_HUMAN = 1, PATTERN_OBJECT = 2
} pattern_label_t;

/* The persistence boundary. Only quantized summary features are stored.
 * Bind the blob to the same board, access point, channel and room layout. */
typedef struct { uint8_t values[PATTERN_FEATURES]; } pattern_example_t;
typedef struct {
    uint32_t version;
    uint8_t count[2], next[2];
    pattern_example_t examples[2][PATTERN_CAPACITY];
} pattern_model_t;

typedef struct {
    uint8_t human_count, object_count, progress, similarity;
    bool ready, recording;
    pattern_label_t target, match;
    const char *result; /* idle, recording, accepted, weak, poor_signal, cancelled */
} pattern_status_t;

/* Time-weighted statistics of a single detector motion episode. */
typedef struct {
    uint32_t start_ms, last_strong_ms, active_ms, strong_ms, samples;
    uint32_t energy, squared, coverage, center, groups[6];
    unsigned peak, pulses, variation, ticks, tick_ms, tick_sum, previous;
    bool high, too_long;
} pattern_episode_t;

typedef struct {
    pattern_model_t model;
    pattern_status_t status;
    pattern_episode_t episode;
    pattern_example_t best;
    uint32_t last_ms, capture_start, match_ms, assessed_ms;
    uint32_t good_ms, best_ms;
    unsigned capture_samples;
    pattern_label_t tentative;
    bool have_sample, moving, broken;
} pattern_t;

bool pattern_model_valid(const pattern_model_t *model);
void pattern_init(pattern_t *p, const pattern_model_t *saved_or_null);
void pattern_reset(pattern_t *p);
bool pattern_start(pattern_t *p, pattern_label_t label, uint32_t now_ms);
void pattern_cancel(pattern_t *p);
/* Feed every accepted CSI frame. True means the model changed and can be saved. */
bool pattern_push(pattern_t *p, const detector_reading_t *reading, uint32_t now_ms);
pattern_status_t pattern_read(const pattern_t *p, uint32_t now_ms);
const char *pattern_label_name(pattern_label_t label);
