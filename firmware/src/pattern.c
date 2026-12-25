#include "pattern.h"

#include <math.h>
#include <string.h>

#define MODEL_VERSION 0x50540101u
#define MAX_GAP_MS 300u
#define MATCH_HOLD_MS 3000u
#define MIN_CAPTURE_FRAMES 64u
#define MIN_STRONG_MS 300u

const char *pattern_label_name(pattern_label_t label)
{
    return label == PATTERN_HUMAN ? "human" : label == PATTERN_OBJECT ? "object" : "unknown";
}

bool pattern_model_valid(const pattern_model_t *m)
{
    if (!m || m->version != MODEL_VERSION) return false;
    for (unsigned c = 0; c < 2; ++c) {
        if (m->count[c] > PATTERN_CAPACITY || m->next[c] >= PATTERN_CAPACITY ||
            (m->count[c] < PATTERN_CAPACITY && m->next[c] != m->count[c])) return false;
        for (unsigned j = 0; j < m->count[c]; ++j) {
            const uint8_t *v = m->examples[c][j].values;
            if (!v[0] || !v[1] || !v[4] || !v[7]) return false;
            for (unsigned k = 0; k < PATTERN_FEATURES; ++k)
                if (v[k] > 100) return false;
        }
    }
    return true;
}

static void counts(pattern_t *p)
{
    p->status.human_count = p->model.count[0];
    p->status.object_count = p->model.count[1];
    p->status.ready = p->status.human_count >= PATTERN_MIN_EXAMPLES &&
                      p->status.object_count >= PATTERN_MIN_EXAMPLES;
}

void pattern_init(pattern_t *p, const pattern_model_t *saved)
{
    /* Accept a snapshot of p->model itself, including on storage rollback. */
    pattern_model_t loaded = {.version = MODEL_VERSION};
    if (pattern_model_valid(saved)) loaded = *saved;
    memset(p, 0, sizeof(*p));
    p->model = loaded;
    p->status.result = "idle";
    counts(p);
}

void pattern_reset(pattern_t *p) { pattern_init(p, NULL); }

static void clear_match(pattern_t *p)
{
    p->status.match = p->tentative = PATTERN_UNKNOWN;
    p->status.similarity = 0;
}

void pattern_cancel(pattern_t *p)
{
    bool recording = p->status.recording;
    pattern_init(p, &p->model);
    if (recording) p->status.result = "cancelled";
}

bool pattern_start(pattern_t *p, pattern_label_t label, uint32_t now)
{
    if (p->status.recording || (label != PATTERN_HUMAN && label != PATTERN_OBJECT))
        return false;
    pattern_cancel(p);
    p->capture_start = now;
    p->status.target = label;
    p->status.result = "recording";
    p->status.recording = true;
    return true;
}

static uint8_t percent(float n)
{
    if (n <= 0) return 0;
    return n >= 100 ? 100 : (uint8_t)(n + 0.5f);
}

/* Restrict statistics to the actual motion, excluding time spent waiting for
 * the user and the detector's quiet release tail. Weight by elapsed time so a
 * burst of HTTP traffic cannot dominate the stored example. */
static void accumulate(pattern_episode_t *e, const detector_reading_t *r,
                       uint32_t now, unsigned dt)
{
    unsigned span = now - e->start_ms;
    if (span > PATTERN_CAPTURE_MS || e->too_long) {
        e->too_long = true;
        return;
    }
    bool strong = r->activity >= r->threshold && r->active_bands >= 3;
    if (!strong && r->activity * 100u < r->threshold * 65u) {
        e->high = false;
        return;
    }
    if (strong) {
        if (!e->high) ++e->pulses;
        e->high = true;
        e->strong_ms += dt;
        e->last_strong_ms = now;
    }
    e->samples++;
    e->active_ms += dt;
    e->energy += dt * r->activity;
    e->squared += dt * r->activity * r->activity;
    e->coverage += dt * r->active_bands;
    /* Use 10 ms units for the first moment to stay within uint32_t. */
    e->center += dt * r->activity * (span / 10u);
    if (r->activity > e->peak) e->peak = r->activity;
    for (unsigned i = 0; i < DETECTOR_BANDS; ++i)
        e->groups[i / 4] += dt * r->bands[i];
    e->tick_sum += dt * r->activity;
    e->tick_ms += dt;
    if (e->tick_ms >= 100) {
        unsigned value = e->tick_sum / e->tick_ms;
        if (e->ticks) e->variation += value > e->previous ?
            value - e->previous : e->previous - value;
        e->previous = value;
        e->ticks++;
        e->tick_ms = e->tick_sum = 0;
    }
}

static bool describe(const pattern_episode_t *e, pattern_example_t *out)
{
    if (e->too_long || e->strong_ms < MIN_STRONG_MS || e->samples < 4 ||
        !e->energy || !e->coverage) return false;
    unsigned span = e->last_strong_ms - e->start_ms;
    if (span < e->active_ms) span = e->active_ms;
    float mean = (float)e->energy / e->active_ms;
    float variance = (float)e->squared / e->active_ms - mean * mean;
    uint8_t *v = out->values;
    v[0] = percent(100.f * span / (span + 1700.f));
    v[1] = percent(100.f * e->strong_ms / (e->strong_ms + 1700.f));
    v[2] = percent(100.f * e->strong_ms / span);
    v[3] = percent(mean);
    v[4] = percent((float)e->peak);
    v[5] = variance > 0 ? percent(2.f * sqrtf(variance)) : 0;
    v[6] = e->ticks > 1 ? percent(2.f * e->variation / (e->ticks - 1)) : 0;
    v[7] = percent(100.f * e->coverage / (DETECTOR_BANDS * e->active_ms));
    if (!v[7]) return false; /* Rounds to no usable spectral coverage. */
    v[8] = percent(15.f * e->pulses);
    v[9] = percent(1000.f * e->center / ((float)e->energy * span));
    for (unsigned i = 0; i < 6; ++i)
        v[10 + i] = percent((float)e->groups[i] / (4.f * e->active_ms));
    return true;
}

/* Weighted RMS feature distance on the 0..100 scale. Duration and spectral
 * spread get extra weight. Match two neighbors per class, so a single unusual
 * example cannot carry the prediction. These are engineering cutoffs, not
 * probabilities or a validated human/object decision boundary. */
static float distance(const pattern_example_t *a, const pattern_example_t *b)
{
    static const uint8_t weight[PATTERN_FEATURES] = {5,4,2,2,1,1,1,3,2,1,1,1,1,1,1,1};
    unsigned sum = 0, total = 0;
    for (unsigned i = 0; i < PATTERN_FEATURES; ++i) {
        int delta = a->values[i] - b->values[i];
        sum += weight[i] * delta * delta;
        total += weight[i];
    }
    return sqrtf((float)sum / total);
}

static pattern_label_t classify(const pattern_model_t *m, const pattern_example_t *x,
                                uint8_t *similarity)
{
    float d[2], nearest[2];
    for (unsigned c = 0; c < 2; ++c) {
        float a = 101.f, b = 101.f;
        for (unsigned j = 0; j < m->count[c]; ++j) {
            float value = distance(x, &m->examples[c][j]);
            if (value < a) { b = a; a = value; }
            else if (value < b) b = value;
        }
        nearest[c] = a;
        d[c] = (a + b) * .5f;
    }
    unsigned best = d[0] < d[1] ? 0 : 1;
    /* A contradictory nearby example is grounds to abstain even if the
     * remaining examples of the competing class are very different. */
    if (d[best] > 14.f || nearest[1 - best] < d[best] + 3.f ||
        d[1 - best] < d[best] + 7.f ||
        d[1 - best] < d[best] * 1.5f) return PATTERN_UNKNOWN;
    *similarity = percent(100.f - d[best]);
    return best ? PATTERN_OBJECT : PATTERN_HUMAN;
}

static void assess(pattern_t *p, uint32_t now, bool ended)
{
    pattern_episode_t *e = &p->episode;
    pattern_example_t x;
    if (p->broken || !describe(e, &x)) {
        clear_match(p);
        return;
    }
    if (p->status.recording) {
        if (ended && e->strong_ms > p->best_ms) {
            p->best_ms = e->strong_ms;
            p->best = x;
        }
        return;
    }
    if (!p->status.ready) return;
    /* A walk may start like a short object motion. Require two consecutive
     * agreements for a provisional match, then reconsider the whole episode. */
    if (!ended && (now - e->start_ms < 1500u || now - p->assessed_ms < 250u)) return;
    p->assessed_ms = now;
    uint8_t similarity = 0;
    pattern_label_t candidate = classify(&p->model, &x, &similarity);
    p->status.match = ended || p->tentative == candidate ? candidate : PATTERN_UNKNOWN;
    p->status.similarity = p->status.match != PATTERN_UNKNOWN ? similarity : 0;
    p->tentative = candidate;
    p->match_ms = now;
}

static bool finish_capture(pattern_t *p)
{
    p->status.recording = false;
    p->status.progress = 100;
    if (p->broken || p->capture_samples < MIN_CAPTURE_FRAMES ||
        p->good_ms < PATTERN_CAPTURE_MS * 9u / 10u) {
        p->status.result = "poor_signal";
        return false;
    }
    if (!p->best_ms) {
        p->status.result = "weak";
        return false;
    }
    unsigned c = p->status.target == PATTERN_OBJECT ? 1 : 0;
    pattern_model_t *m = &p->model;
    m->examples[c][m->next[c]] = p->best;
    m->next[c] = (m->next[c] + 1u) % PATTERN_CAPACITY;
    if (m->count[c] < PATTERN_CAPACITY) ++m->count[c];
    counts(p);
    p->status.result = "accepted";
    return true;
}

bool pattern_push(pattern_t *p, const detector_reading_t *r, uint32_t now)
{
    bool training = p->status.recording;
    unsigned dt = p->have_sample ? now - p->last_ms : 0;
    if (p->have_sample && dt == 0) return false;
    p->last_ms = now;
    p->have_sample = true;
    bool good = r && r->online && r->calibrated && !r->unstable && r->quality >= 50 &&
                r->rate_hz >= 8.f && r->activity <= 100 && r->active_bands <= DETECTOR_BANDS &&
                r->threshold && r->threshold <= 100 && dt <= MAX_GAP_MS;
    if (!good) {
        clear_match(p);
        if (training || p->moving || (r && r->motion)) p->broken = true;
    }
    if (good && r->motion && !p->moving) {
        clear_match(p);
        memset(&p->episode, 0, sizeof(p->episode));
        p->episode.start_ms = now;
        p->moving = true;
    }
    if (good && p->moving) {
        if (r->motion) accumulate(&p->episode, r, now, dt);
        assess(p, now, !r->motion);
        p->moving = r->motion;
    }
    if (!training) {
        if (good && !r->motion) p->broken = false;
        if (!p->moving && now - p->match_ms >= MATCH_HOLD_MS) clear_match(p);
        return false;
    }
    uint32_t elapsed = now - p->capture_start;
    if (good) {
        p->capture_samples++;
        p->good_ms += dt;
    }
    if (elapsed < PATTERN_CAPTURE_MS) {
        p->status.progress = (uint8_t)(elapsed * 100u / PATTERN_CAPTURE_MS);
        return false;
    }
    if (p->moving) assess(p, now, true);
    bool accepted = finish_capture(p);
    /* Never compare a just-recorded clip with itself on the next sample. */
    p->broken = p->moving;
    return accepted;
}

pattern_status_t pattern_read(const pattern_t *p, uint32_t now)
{
    pattern_status_t out = p->status;
    if (!p->have_sample || now - p->last_ms > MAX_GAP_MS ||
        now - p->match_ms >= MATCH_HOLD_MS) {
        out.match = PATTERN_UNKNOWN;
        out.similarity = 0;
    }
    return out;
}
