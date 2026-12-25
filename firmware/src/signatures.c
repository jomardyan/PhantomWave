#include "signatures.h"

#include <string.h>

#define VERSION 0x53494701u
#define TICK_MS 100u
#define WINDOW_MS 4000u
#define QUIET_MS 900u
#define MATCH_HOLD_MS 3200u
#define MIN_HITS 3u

/* Restrict user labels to a small printable alphabet. They can safely appear
 * inside JSON strings, but never need to be interpreted as HTML or topics. */
static bool label_valid(const char *s)
{
    if (!s || !s[0] || *s == ' ') return false;
    for (unsigned i = 0; i <= SIGNATURE_NAME_MAX; ++i) {
        char ch = s[i];
        if (!ch) return i > 0 && s[i - 1] != ' ';
        if (!(ch >= 'a' && ch <= 'z') && !(ch >= 'A' && ch <= 'Z') &&
            !(ch >= '0' && ch <= '9') && ch != ' ' && ch != '_' && ch != '-') return false;
    }
    return false;
}

bool signatures_model_valid(const signatures_model_t *m)
{
    if (!m || m->version != VERSION) return false;
    for (unsigned i = 0; i < SIGNATURE_SLOTS; ++i) {
        unsigned n = m->counts[i];
        if (n > SIGNATURE_EXAMPLES || m->next[i] >= SIGNATURE_EXAMPLES) return false;
        if (n < SIGNATURE_EXAMPLES && m->next[i] != n) return false;
        if (n ? !label_valid(m->names[i]) : m->names[i][0] != 0) return false;
        for (unsigned j = 0; j < n; ++j) {
            const signature_example_t *e = &m->examples[i][j];
            if (e->span < MIN_HITS || e->span > 40 || !e->pulses || e->pulses > e->span ||
                e->duty > 100 || !e->duty || e->peak > 100 || !e->peak || e->coverage > 100 ||
                e->sustained > 1 || (i < 3 && e->sustained)) return false;
            for (unsigned k = 0; k < 12; ++k) if (e->rhythm[k] > 100) return false;
            for (unsigned k = 0; k < 6; ++k) if (e->bands[k] > 100) return false;
        }
    }
    return true;
}

static void sync_labels(signatures_t *s)
{
    memcpy(s->status.names, s->model.names, sizeof(s->model.names));
    memcpy(s->status.counts, s->model.counts, sizeof(s->model.counts));
}

void signatures_init(signatures_t *s, const signatures_model_t *saved)
{
    memset(s, 0, sizeof(*s));
    if (signatures_model_valid(saved)) s->model = *saved;
    else s->model.version = VERSION;
    sync_labels(s);
    s->status.result = "idle";
}

static void reset_stream(signatures_t *s)
{
    s->length = s->recorded = s->best_hits = 0;
    s->started = s->recording = s->seen_motion = s->repeating = false;
    s->held_alert = s->passing = false;
    s->status.match = s->status.similarity = 0;
    s->status.alert = s->status.muted = false;
}

void signatures_cancel(signatures_t *s)
{
    if (s->status.busy) {
        s->status.result = "cancelled";
        s->status.busy = false;
        s->status.progress = 0;
    }
    reset_stream(s);
}

bool signatures_command(signatures_t *s, const char *action, int slot,
                        const char *name, uint32_t now)
{
    if (!action) return false;
    if (!strcmp(action, "cancel")) {
        if (!s->status.busy) return false;
        signatures_cancel(s);
        return true;
    }
    if (s->status.busy || slot < 1 || slot > SIGNATURE_SLOTS) return false;
    unsigned i = (unsigned)slot - 1;
    if (!strcmp(action, "clear")) {
        s->model.counts[i] = s->model.next[i] = 0;
        memset(s->model.names[i], 0, sizeof(s->model.names[i]));
        memset(s->model.examples[i], 0, sizeof(s->model.examples[i]));
        reset_stream(s);
        sync_labels(s);
        s->status.slot = slot;
        s->status.progress = 0;
        s->status.result = "cleared";
        return true;
    }
    if (strcmp(action, "record") || !label_valid(name)) return false;
    if (s->model.counts[i] && strcmp(s->model.names[i], name)) return false;
    for (unsigned j = 0; j < SIGNATURE_SLOTS; ++j)
        if (i != j && !strcmp(s->model.names[j], name)) return false;
    reset_stream(s);
    memcpy(s->pending, name, strlen(name) + 1);
    s->status.slot = slot;
    s->status.busy = true;
    s->status.result = "preparing";
    s->status.progress = 0;
    s->prep_at = now;
    return true;
}

/* Store at most four seconds of 100 ms measurements. The tick index comes
 * from the sample clock, so a change in packet rate does not stretch a wave.
 * Capture and inference both use the same trimming and pulse segmentation. */
static void observe(signatures_t *s, const detector_reading_t *r, uint32_t now)
{
    bool high = r->activity >= r->threshold && r->active_bands >= 3;
    if (!s->length) {
        if (!high) return;
        s->episode_at = now;
        memset(s->ticks, 0, sizeof(s->ticks));
        s->seen_motion = false;
    }
    unsigned index = (now - s->episode_at) / TICK_MS;
    if (index >= 40) return;
    if (high) s->strong_at = now;
    s->length = index + 1;
    s->seen_motion |= r->motion;
    signature_tick_t *t = &s->ticks[index];
    unsigned n = t->samples;
    t->level = (t->level * n + r->activity + n / 2) / (n + 1);
    t->coverage = (t->coverage * n + r->active_bands * 100u / DETECTOR_BANDS + n / 2) / (n + 1);
    for (unsigned i = 0; i < 6; ++i) {
        unsigned v = 0;
        for (unsigned j = 0; j < 4; ++j) v += r->bands[4 * i + j];
        t->bands[i] = (t->bands[i] * n + (v + 2) / 4 + n / 2) / (n + 1);
    }
    t->samples++;
    t->hits += high;
}

static unsigned describe(const signatures_t *s, signature_example_t *e)
{
    unsigned hits = 0, count = 0, coverage = 0, group[6] = {0};
    unsigned quiet = 2, run = 0;
    if (!s->seen_motion) return 0;
    for (unsigned i = 0; i < s->length; ++i) {
        const signature_tick_t *t = &s->ticks[i];
        if (!t->samples || t->hits * 2u < t->samples) {
            ++quiet;
            run = 0;
            continue;
        }
        ++hits;
        if (++run == 2 && quiet >= 2) {
            ++e->pulses;
            quiet = 0;
        }
        if (run >= 2) quiet = 0;
        e->span = i + 1;
        if (t->level > e->peak) e->peak = t->level;
        coverage += t->coverage;
        for (unsigned j = 0; j < 6; ++j) group[j] += t->bands[j];
    }
    if (hits < MIN_HITS || !e->pulses) return 0;
    for (unsigned i = 0; i < e->span; ++i) count += s->ticks[i].samples != 0;
    if (count * 4 < e->span * 3u) return 0;
    e->duty = hits * 100 / e->span;
    e->coverage = coverage / hits;
    e->sustained = e->span >= 32;
    for (unsigned j = 0; j < 6; ++j) e->bands[j] = group[j] / hits;
    for (unsigned j = 0; j < 12; ++j) {
        unsigned start = j * e->span / 12;
        unsigned end = ((j + 1) * e->span + 11) / 12;
        unsigned sum = 0, ticks = 0;
        for (unsigned k = start; k < end; ++k) {
            if (!s->ticks[k].samples) continue;
            sum += s->ticks[k].level;
            ++ticks;
        }
        if (!ticks) return 0;
        e->rhythm[j] = sum / ticks;
    }
    return hits;
}

static unsigned delta(unsigned a, unsigned b)
{
    return a > b ? a - b : b - a;
}

static unsigned distance(const signature_example_t *a, const signature_example_t *b)
{
    if (a->sustained != b->sustained) return 100;
    if (a->pulses != b->pulses && (!a->sustained || delta(a->pulses, b->pulses) > 1)) return 100;
    unsigned span = delta(a->span, b->span) * 200 / (a->span + b->span + 4);
    unsigned peak = delta(a->peak, b->peak), cover = delta(a->coverage, b->coverage);
    unsigned duty = delta(a->duty, b->duty), rhythm = 0, band = 0;
    if (span > 35 || peak > 27 || cover > 24 || duty > 22) return 100;
    for (unsigned i = 0; i < 12; ++i) rhythm += delta(a->rhythm[i], b->rhythm[i]);
    for (unsigned i = 0; i < 6; ++i) band += delta(a->bands[i], b->bands[i]);
    rhythm /= 12;
    band /= 6;
    if (band > 21 || rhythm > 22) return 100;
    return (18 * span + 12 * peak + 14 * cover + 14 * duty + 24 * rhythm + 18 * band) / 100;
}

/* Require two nearby examples, a margin over the next class and no strong
 * counterexample in another trained class. Ambiguity never mutes an alert. */
static unsigned classify(const signatures_model_t *m, const signature_example_t *x,
                         uint8_t *similarity)
{
    unsigned best = 101, runner = 101, winner = 0;
    unsigned nearest[SIGNATURE_SLOTS];
    for (unsigned i = 0; i < SIGNATURE_SLOTS; ++i) {
        nearest[i] = 101;
        if (m->counts[i] != SIGNATURE_EXAMPLES) continue;
        unsigned second = 101;
        for (unsigned j = 0; j < SIGNATURE_EXAMPLES; ++j) {
            unsigned d = distance(x, &m->examples[i][j]);
            if (d < nearest[i]) { second = nearest[i]; nearest[i] = d; }
            else if (d < second) second = d;
        }
        unsigned score = (nearest[i] + second + 1) / 2;
        if (score < best) { runner = best; best = score; winner = i; }
        else if (score < runner) runner = score;
    }
    if (best > 13 || runner < best + 6) return 0;
    for (unsigned i = 0; i < SIGNATURE_SLOTS; ++i)
        if (i != winner && nearest[i] < best + 3) return 0;
    *similarity = 100 - best;
    return winner + 1;
}

static void pass_motion(signatures_t *s, uint32_t now)
{
    s->status.match = s->status.similarity = 0;
    s->status.muted = false;
    s->passing = s->held_alert = true;
    s->alert_at = now;
}

static void finish_episode(signatures_t *s, uint32_t now, bool full, bool filtering)
{
    signature_example_t e = {0};
    unsigned hits = describe(s, &e);
    if (s->recording) {
        if (hits > s->best_hits && (s->status.slot > 3 || (!s->repeating && !e.sustained))) {
            s->best_hits = hits;
            s->best = e;
        }
    } else if (s->seen_motion) {
        uint8_t similarity = 0;
        unsigned match = hits ? classify(&s->model, &e, &similarity) : 0;
        /* A long disturbance cannot turn into a gesture on a window boundary.
         * Compare a short tail against the same sustained source, relaxing
         * only its duration. A different or ambiguous tail passes through. */
        if (s->repeating && match <= 3) match = 0;
        if (!match && s->repeating && !full && s->status.muted && hits && !e.sustained) {
            e.span = 40;
            e.sustained = 1;
            unsigned tail = classify(&s->model, &e, &similarity);
            if (tail == s->status.match) match = tail;
        }
        if (match <= 3 && filtering) pass_motion(s, now);
        if (match) {
            bool same = s->repeating && match == s->status.match;
            s->status.match = match;
            s->status.similarity = similarity;
            s->status.muted = match > 3;
            s->matched_at = now;
            if (!same) {
                ++s->status.sequence;
                if (match > 3) ++s->status.suppressed;
            }
        } else {
            s->status.match = s->status.similarity = 0;
            s->status.muted = false;
        }
    }
    s->repeating = full && s->seen_motion && now - s->strong_at < QUIET_MS;
    s->length = 0;
    s->seen_motion = false;
}

static bool finish_capture(signatures_t *s)
{
    bool accepted = s->recorded >= 72 && s->best_hits;
    s->status.result = s->recorded < 72 ? "poor_signal" : accepted ? "accepted" : "weak";
    s->status.busy = false;
    s->status.progress = 100;
    if (accepted) {
        unsigned i = s->status.slot - 1;
        signatures_model_t *m = &s->model;
        m->examples[i][m->next[i]] = s->best;
        m->next[i] = (m->next[i] + 1) % SIGNATURE_EXAMPLES;
        if (m->counts[i] < SIGNATURE_EXAMPLES) ++m->counts[i];
        memcpy(m->names[i], s->pending, strlen(s->pending) + 1);
        sync_labels(s);
    }
    reset_stream(s);
    return accepted;
}

bool signatures_push(signatures_t *s, const detector_reading_t *r, uint32_t now)
{
    /* A packet may already be queued when the capture command arrives. */
    if (s->status.busy && (int32_t)(now - s->prep_at) < 0) return false;
    uint32_t dt = s->started ? now - s->last_ms : 0;
    if (s->started && !dt) return false;
    bool good = r && r->online && r->calibrated && !r->unstable && !r->gap_reset &&
                r->rate_hz >= 10.0f && r->quality >= 60 && r->activity <= 100 &&
                r->threshold && r->threshold <= 100 && r->active_bands <= DETECTOR_BANDS &&
                dt <= 200;
    if (good) {
        for (unsigned i = 0; i < DETECTOR_BANDS; ++i) if (r->bands[i] > 100) good = false;
    }
    if (!good) {
        if (s->status.busy) {
            s->status.busy = false;
            s->status.result = "poor_signal";
        }
        reset_stream(s);
        s->started = true;
        s->last_ms = now;
        s->status.alert = r && r->online && r->calibrated && r->motion;
        return false;
    }
    s->started = true;
    s->last_ms = now;
    if (s->status.busy) {
        uint32_t elapsed = now - s->prep_at;
        s->status.alert = r->motion;
        if (elapsed < SIGNATURE_PREP_MS) {
            s->status.progress = elapsed * 100 / SIGNATURE_PREP_MS;
            return false;
        }
        elapsed -= SIGNATURE_PREP_MS;
        if (elapsed >= SIGNATURE_CAPTURE_MS) {
            if (s->length) finish_episode(s, now, false, false);
            return finish_capture(s);
        }
        s->recording = true;
        s->status.result = "recording";
        s->status.progress = elapsed * 100 / SIGNATURE_CAPTURE_MS;
        ++s->recorded;
    }
    bool filter = !s->status.busy && (s->model.counts[3] == SIGNATURE_EXAMPLES ||
                  s->model.counts[4] == SIGNATURE_EXAMPLES || s->model.counts[5] == SIGNATURE_EXAMPLES);
    if (s->length && (now - s->episode_at >= WINDOW_MS || now - s->strong_at >= QUIET_MS)) {
        finish_episode(s, now, now - s->episode_at >= WINDOW_MS, filter);
    }
    if (s->repeating && now - s->strong_at >= QUIET_MS) s->repeating = false;
    observe(s, r, now);
    if (filter && r->motion && !s->length && !s->repeating) pass_motion(s, now);
    if (!r->motion) s->passing = false;
    if (s->held_alert && now - s->alert_at >= 1400u) s->held_alert = false;
    s->status.alert = filter ? s->held_alert || s->passing : r->motion;
    return false;
}

signatures_status_t signatures_read(const signatures_t *s, uint32_t now)
{
    signatures_status_t out = s->status;
    bool stale = !s->started || now - s->last_ms > 300u;
    if (stale || now - s->matched_at >= MATCH_HOLD_MS) {
        out.match = out.similarity = 0;
        out.muted = false;
    }
    if (stale) out.alert = false;
    return out;
}
