#pragma once

#include "detector.h"

#define SIGNATURE_SLOTS 6
#define SIGNATURE_EXAMPLES 3
#define SIGNATURE_NAME_MAX 20
#define SIGNATURE_PREP_MS 3000u
#define SIGNATURE_CAPTURE_MS 8000u

/* Slots 1..3 teach a gesture sequence. Slots 4..6 teach competing noise
 * profiles. Feature summaries are portable across boots on the same link. */
typedef struct {
    uint8_t span, pulses, duty, peak, coverage, sustained;
    uint8_t rhythm[12], bands[6];
} signature_example_t;

typedef struct {
    uint32_t version;
    char names[SIGNATURE_SLOTS][SIGNATURE_NAME_MAX + 1];
    uint8_t counts[SIGNATURE_SLOTS], next[SIGNATURE_SLOTS];
    signature_example_t examples[SIGNATURE_SLOTS][SIGNATURE_EXAMPLES];
} signatures_model_t;

typedef struct {
    char names[SIGNATURE_SLOTS][SIGNATURE_NAME_MAX + 1];
    uint8_t counts[SIGNATURE_SLOTS];
    const char *result;
    uint8_t slot, progress, match, similarity;
    bool busy, alert, muted;
    uint32_t sequence, suppressed;
} signatures_status_t;

typedef struct {
    uint8_t level, coverage, bands[6];
    uint8_t samples, hits;
} signature_tick_t;

typedef struct {
    signatures_model_t model;
    signatures_status_t status;
    char pending[SIGNATURE_NAME_MAX + 1];
    uint32_t prep_at, last_ms, episode_at, strong_at, matched_at, alert_at;
    unsigned recorded, length, best_hits;
    bool recording, started, seen_motion, repeating, held_alert, passing;
    signature_example_t best;
    signature_tick_t ticks[40];
} signatures_t;

bool signatures_model_valid(const signatures_model_t *model);
void signatures_init(signatures_t *sig, const signatures_model_t *saved_or_null);
/* "record" (slot 1..6 and name), "clear" (slot), or "cancel". A successful
 * clear must be saved immediately. Check signal/link before recording. */
bool signatures_command(signatures_t *sig, const char *action, int slot,
                        const char *name, uint32_t now);
void signatures_cancel(signatures_t *sig);
/* Feed accepted frames. A true return requests persistence of sig->model. */
bool signatures_push(signatures_t *sig, const detector_reading_t *reading, uint32_t now);
signatures_status_t signatures_read(const signatures_t *sig, uint32_t now);
