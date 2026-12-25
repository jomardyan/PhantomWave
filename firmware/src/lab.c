#include "lab.h"
#include <math.h>

void lab_sample(spectrum_t *s, const detector_t *d, uint64_t now)
{
    if (!d->output.online || !d->output.calibrated || d->output.gap_reset) {
        s->count = s->next = 0;
        return;
    }
    // Preserve the static channel shape separately from the activity heatmap.
    // The micro trace is signed contrast between the two halves of the LLTF,
    // with the slow component removed. A broadband gain step largely cancels.
    float contrast = 0;
    for (unsigned i = 0; i < DETECTOR_BANDS; ++i) {
        float v = d->slow[i] * 100.f;
        s->fingerprint[i] = (uint8_t)fminf(255.f, fmaxf(0.f, v + .5f));
        float residual = d->fast[i] - d->slow[i];
        contrast += i < DETECTOR_BANDS / 2 ? residual : -residual;
    }
    contrast *= 10000.f / DETECTOR_BANDS;
    s->samples[s->next] = (micro_sample_t){
        .at = now, .value = (int16_t)lroundf(fmaxf(-32767, fminf(32767, contrast)))
    };
    s->next = (s->next + 1) % MICRO_CAPACITY;
    if (s->count < MICRO_CAPACITY) ++s->count;
}

bool stealth_start(stealth_t *g, const detector_reading_t *r, int level, uint64_t now)
{
    if (g->active || level < 1 || level > 3 || !r->online || !r->calibrated ||
        r->unstable || r->quality < 60) return false;
    int limit = r->threshold + (2 - level) * 12;
    *g = (stealth_t){.round = g->round + 1, .start = now + 5000, .level = level,
        .threshold = limit < 12 ? 12 : limit, .phase = "ready", .active = true, .remaining_ms = 5000};
    return true;
}

void stealth_stop(stealth_t *g, const char *phase, uint64_t now)
{
    if (g->active) {
        g->active = false;
        g->phase = phase;
        g->finish = now;
        g->remaining_ms = 0;
    }
}

void stealth_tick(stealth_t *g, const detector_reading_t *r, uint64_t now, bool fresh)
{
    if (!g->active) return;
    if (!r->online || !r->calibrated || r->unstable || r->gap_reset || r->quality < 50) {
        stealth_stop(g, "signal", now);
        return;
    }
    if (now < g->start) {
        g->remaining_ms = g->start - now;
        return;
    }
    // An idle CPU tick or a run of dropped frames cannot win a round.
    if (!fresh) return;
    uint32_t dt = now - (g->last ? g->last : g->start);
    g->last = now;
    if (dt > 300) {
        stealth_stop(g, "signal", now);
        return;
    }
    g->phase = "playing";
    uint64_t end = g->start + 20000;
    g->remaining_ms = now < end ? end - now : 0;
    if (r->activity > g->peak) g->peak = r->activity;
    g->energy += r->activity * dt;
    unsigned bands = 0;
    for (unsigned i = 0; i < DETECTOR_BANDS; ++i) bands += r->bands[i] >= g->threshold;
    if (r->activity >= g->threshold && bands >= 3) {
        if (g->hits++) g->over_ms += dt;
        if (g->hits >= 3 && g->over_ms >= 120) {
            g->score = 0;
            stealth_stop(g, "detected", now);
            return;
        }
    } else g->hits = g->over_ms = 0;
    // Up to 700 points for low integrated activity, 300 for a low peak.
    unsigned cost = (g->energy * 700u / 20000u + g->peak * 300u) / g->threshold;
    g->score = cost < 1000 ? 1000 - cost : 0;
    if (!g->remaining_ms) stealth_stop(g, "clear", now);
}
