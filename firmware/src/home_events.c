#include "home_events.h"

home_output_t home_events_step(home_events_t *state, const home_sample_t *sample,
                               uint64_t now, bool paired, bool filter,
                               bool alerts, uint8_t strong_threshold)
{
    home_output_t out = {0};
    out.valid = sample->linked && sample->valid && now >= sample->at && now - sample->at < 2000;
    const bool active = alerts && out.valid;
    out.motion = active && (filter ? sample->alert : sample->motion);
    out.changed = active && sample->changed;

    // Never carry a raw detection into filtered occupancy or across a signal gap.
    if (!active || state->prev_filter != filter) {
        state->held = false;
        state->last_motion = 0;
        state->strong_held = false;
    }
    if (out.motion) {
        // Re-reading the same snapshot must not extend the hold.
        state->last_motion = sample->at;
        state->held = true;
    } else if (state->held && now - state->last_motion >= 1000u * sample->hold) {
        state->held = false;
    }
    out.occupied = state->held;

    // Keep a brief strong peak visible for automations independently of the
    // presence hold. A new threshold cannot inherit an earlier peak.
    if (strong_threshold != state->prev_threshold) state->strong_held = false;
    if (out.motion && strong_threshold >= 1 && strong_threshold <= 100 &&
        sample->activity >= strong_threshold) {
        state->last_strong = sample->at;
        state->strong_held = true;
    } else if (state->strong_held && now - state->last_strong >= 2000) {
        state->strong_held = false;
    }
    out.strong = state->strong_held;
    state->prev_threshold = strong_threshold;
    state->prev_filter = filter;

    // Consume every serial, even if delivery is impossible. No replay on pairing,
    // recovery from lost samples, or repeated reads of a recognized gesture.
    if (active && paired && state->prev_paired && sample->serial != state->seen &&
        sample->slot >= 1 && sample->slot <= 3 && now < sample->gesture_until) {
        out.gesture = sample->slot;
    }
    state->seen = sample->serial;
    state->prev_paired = paired;
    return out;
}
