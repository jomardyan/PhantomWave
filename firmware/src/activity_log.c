#include "activity_log.h"

#include <string.h>

// Keep only canonical literals, even if the caller passes a transient buffer.
static const char *label(const char *match)
{
    if (match && !strcmp(match, "human")) return "human";
    if (match && !strcmp(match, "object")) return "object";
    return "unknown";
}

static activity_event_t *append(activity_log_t *log, uint64_t now, const char *type)
{
    if (log->event_count < ACTIVITY_LOG_CAPACITY) ++log->event_count;
    memmove(log->events + 1, log->events, (log->event_count - 1) * sizeof(log->events[0]));
    if (!++log->next_id) ++log->next_id;  // Zero means no active record.
    log->events[0] = (activity_event_t){
        .id = log->next_id, .at = now, .type = type, .match = "unknown"
    };
    return log->events;
}

// No event pointer survives an append. A long-running change may have aged
// out while many motion episodes occurred, in which case only totals update.
static activity_event_t *find(activity_log_t *log, uint32_t id)
{
    if (!id) return NULL;
    for (unsigned i = 0; i < log->event_count; ++i) {
        if (log->events[i].id == id) return &log->events[i];
    }
    return NULL;
}

static void interrupt_motion(activity_log_t *log)
{
    activity_event_t *motion = find(log, log->motion_id);
    if (motion) {
        motion->interrupted = true;
        motion->match = "unknown";  // No complete episode to compare.
    }
    log->motion_id = 0;
    log->active_ms = 0;
}

static void interrupt(activity_log_t *log)
{
    interrupt_motion(log);
    activity_event_t *scene = find(log, log->scene_id);
    if (scene) scene->interrupted = true;
    log->scene_id = 0;
    log->ready = false;
}

static void motion_update(activity_log_t *log, uint64_t now,
                          const detector_reading_t *r, const char *match)
{
    if (!log->motion_id) {
        if (!r->motion) return;
        log->motion_id = append(log, now, "motion")->id;
        log->motion_start = now;
        log->motion_peak = 0;
        memset(log->spectrum, 0, sizeof(log->spectrum));
        log->frames = 0;
        log->above = false;
        log->has_motion = true;
        ++log->motion_count;
    }

    uint64_t elapsed = now - log->motion_start;
    log->motion_ms += elapsed - log->active_ms;
    log->active_ms = elapsed;
    if (r->motion) {
        log->last_motion_ms = now;
        if (r->activity > log->motion_peak) log->motion_peak = r->activity;
    }
    const char *result = label(match);
    activity_event_t *start = find(log, log->motion_id);
    if (start) {
        start->duration_ms = elapsed;
        start->peak = log->motion_peak;
        start->match = result;
        if (r->motion && log->frames < 10000000) {
            ++log->frames;
            for (unsigned i = 0; i < DETECTOR_BANDS; ++i) {
                log->spectrum[i] += r->bands[i];
                start->dna[i] = (log->spectrum[i] + log->frames / 2) / log->frames;
            }
            if (!log->above && r->activity >= r->threshold) {
                log->above = true;
                if (start->pulses < 255) ++start->pulses;
            } else if (r->activity * 10 < r->threshold * 7) log->above = false;
        }
    }
    if (!r->motion) {
        // The classifier can revise a tentative match on the falling edge.
        activity_event_t *end = append(log, now, "idle");
        end->duration_ms = elapsed;
        end->peak = log->motion_peak;
        end->match = result;
        log->motion_id = 0;
        log->active_ms = 0;
    }
}

static void scene_update(activity_log_t *log, uint64_t now, const detector_reading_t *r)
{
    if (!log->scene_id) {
        if (!r->changed) return;
        log->scene_id = append(log, now, "changed")->id;
        log->scene_start = now;
        log->scene_peak = r->scene_score;
        ++log->change_count;
    }
    // Measure the settled scene, ignoring transient motion on the same link.
    if (r->changed && !r->motion && r->scene_score > log->scene_peak)
        log->scene_peak = r->scene_score;
    activity_event_t *start = find(log, log->scene_id);
    if (start) {
        start->duration_ms = now - log->scene_start;
        start->peak = log->scene_peak;
    }
    if (!r->changed) {
        activity_event_t *end = append(log, now, "restored");
        end->duration_ms = now - log->scene_start;
        end->peak = log->scene_peak;
        log->scene_id = 0;
    }
}

void activity_log_update(activity_log_t *log, uint64_t now, const detector_reading_t *r,
                         const char *match, bool calibration_grace)
{
    if (!r->online && !calibration_grace) {
        // Boot has no prior link to lose. A real dropout interrupts, rather
        // than completes, ongoing episodes at their last valid observation.
        if (!log->lost && (log->ready || log->calibrating)) {
            interrupt(log);
            log->calibrating = false;
            log->lost = true;
            log->lost_at = now;
            append(log, now, "no_signal");
        }
        return;
    }
    if (log->lost && r->online) {
        append(log, now, "recovered")->duration_ms = now - log->lost_at;
        log->lost = false;
    }
    if (!r->online || !r->calibrated) {
        if (!log->calibrating) {
            interrupt(log);
            log->calibrating = true;
            append(log, now, "calibrating");
        }
        return;
    }
    if (!log->ready) {
        log->calibrating = false;
        log->ready = true;
        append(log, now, "calibrated");
    }
    // Motion and a displaced baseline can coexist. Only their own edges
    // create records, independent of which one the UI currently emphasizes.
    // A short packet gap resets motion filters but keeps the calibrated
    // scene. Its first frame cannot tell us whether movement really stopped.
    if (r->gap_reset) {
        interrupt_motion(log);
        return;
    }
    motion_update(log, now, r, match);
    scene_update(log, now, r);
}
