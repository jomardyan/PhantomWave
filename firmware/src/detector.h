#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DETECTOR_BANDS 24
#define DETECTOR_CALIBRATION_MS 12000u

typedef struct {
    bool online, calibrated, motion, presence, changed;
    uint8_t progress, activity, threshold, bands[DETECTOR_BANDS];
    float rate_hz;
    uint8_t active_bands;  /* Number of bands above the movement threshold. */
    uint8_t scene_score;   /* Scaled drift. 50 is the scene-change threshold. */
    uint8_t quality;       /* Link and calibration diagnostics, not a probability. */
    uint16_t calibration_samples;
    bool unstable, gap_reset; /* gap_reset interrupts motion when samples pause. */
} detector_reading_t;

/* Allocate one instance per link. Only the detector functions should edit it.
 * Serialize all access, including reads, if more than one task uses it. */
typedef struct {
    detector_reading_t output;
    uint32_t hold_ms, last_ms, rate_start_ms, baseline_start_ms, last_motion_ms;
    unsigned rate_count, sample_count, noise_count, trip_count;
    unsigned trip_ms, quiet_ms, change_ms;
    unsigned gap_ms, previous_gap_ms, rejected_ms, recovery_ms;
    float previous[DETECTOR_BANDS], older[DETECTOR_BANDS];
    float fast[DETECTOR_BANDS], slow[DETECTOR_BANDS], baseline[DETECTOR_BANDS];
    float noise_mean, noise_m2, noise_scale;
    bool have_sample;
} detector_t;

void detector_init(detector_t *d, uint8_t sensitivity, uint32_t hold_seconds);
void detector_configure(detector_t *d, uint8_t sensitivity, uint32_t hold_seconds);
void detector_calibrate(detector_t *d);

/* iq must begin with a 20 MHz LLTF in ESP-IDF CSI order. now_ms is a wrapping
 * monotonic millisecond clock. Returns false for invalid or rate-limited frames. */
bool detector_push(detector_t *d, const int8_t *iq, size_t len,
                   bool first_word_invalid, uint32_t now_ms);
detector_reading_t detector_read(const detector_t *d, uint32_t now_ms);

#ifdef __cplusplus
}
#endif
