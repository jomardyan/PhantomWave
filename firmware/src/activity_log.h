#pragma once

#include "detector.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ACTIVITY_LOG_CAPACITY 24

typedef struct {
    uint64_t at, duration_ms;
    uint32_t id;
    const char *type, *match;
    uint8_t peak;
    bool interrupted;
    uint8_t dna[DETECTOR_BANDS], pulses;
} activity_event_t;

/* Zero-initialize once per boot. All timestamps use the board's monotonic
 * millisecond clock. One lock must protect both update and snapshot. */
typedef struct {
    activity_event_t events[ACTIVITY_LOG_CAPACITY];  // Newest first.
    unsigned event_count;
    uint32_t motion_count, change_count;
    uint64_t motion_ms, active_ms, last_motion_ms;
    bool has_motion;

    // Internal state. Active events may fall out of the bounded history.
    uint32_t next_id, motion_id, scene_id;
    uint64_t motion_start, scene_start, lost_at;
    uint8_t motion_peak, scene_peak;
    uint32_t spectrum[DETECTOR_BANDS], frames;
    bool above;
    bool lost, calibrating, ready;
} activity_log_t;

/* Call after the matcher, including the first frame when motion ends.
 * calibration_grace suppresses the expected initial gap on calibration.
 * last_motion_ms is a timestamp, valid only if has_motion is true.
 * motion_ms includes active_ms. Both count detector-active time. */
void activity_log_update(activity_log_t *log, uint64_t uptime_ms,
                         const detector_reading_t *reading,
                         const char *match, bool calibration_grace);

#ifdef __cplusplus
}
#endif
