/* Host-only synthetic feature tests. These check bounds and abstention, not
 * the ability to identify a real human.
 * cc -std=c99 -O2 -Wall -Wextra -Werror -Ifirmware/src tests/pattern_test.c \
 *    firmware/src/pattern.c -lm -o pattern_test && ./pattern_test
 */
#include "pattern.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

enum trace { QUIET, WALK, SWING, UNKNOWN, BLIP };

static detector_reading_t sample(enum trace trace, unsigned elapsed, unsigned variation)
{
    detector_reading_t r = {
        .online = true, .calibrated = true, .quality = 94, .rate_hz = 20,
        .threshold = 38, .activity = 7
    };
    if (trace == QUIET) return r;
    unsigned duration = trace == WALK ? 3100 : trace == SWING ? 750 :
                        trace == BLIP ? 150 : 6200;
    duration += variation * 20;
    if (elapsed >= duration + 700) return r;
    r.motion = true;
    if (elapsed >= duration) return r;
    if (trace == WALK) {
        r.activity = (elapsed / 250u) % 2 ? 61 : 89;
        r.active_bands = 18;
        for (unsigned i = 0; i < DETECTOR_BANDS; ++i)
            r.bands[i] = i % 4 ? r.activity - 7 : 19;
    } else if (trace == UNKNOWN) {
        r.activity = 99;
        r.active_bands = 5;
        for (unsigned i = 19; i < 24; ++i) r.bands[i] = 100;
    } else {
        r.activity = 70 - elapsed / 40;
        r.active_bands = 7;
        for (unsigned i = 0; i < 7; ++i) r.bands[i] = 60;
    }
    r.activity += variation % 3;
    return r;
}

static bool record(pattern_t *p, uint32_t *now, pattern_label_t label, enum trace type,
                   unsigned variation, bool bad_link)
{
    assert(pattern_start(p, label, *now));
    assert(!pattern_start(p, PATTERN_OBJECT, *now));
    unsigned delay = 800 + variation * 100;
    for (unsigned ms = 0; ms <= PATTERN_CAPTURE_MS; ms += 50) {
        detector_reading_t r = sample(ms < delay ? QUIET : type, ms - delay, variation);
        if (bad_link && ms >= 1200 && ms < 2300) r.quality = 20;
        bool saved = pattern_push(p, &r, *now + ms);
        pattern_status_t s = pattern_read(p, *now + ms);
        assert(s.match == PATTERN_UNKNOWN && s.similarity == 0);
        if (ms == PATTERN_CAPTURE_MS) {
            assert(!s.recording && s.progress == 100);
            *now += ms + 50;
            return saved;
        }
        assert(!saved && s.recording && s.progress < 100);
    }
    return false;
}

static pattern_status_t infer(pattern_t *p, uint32_t *now, enum trace type,
                              unsigned variation, bool bad_link)
{
    for (unsigned ms = 0; ms < 8500;) {
        detector_reading_t r = sample(type, ms, variation);
        if (bad_link && ms >= 350 && ms < 550) r.unstable = true;
        assert(!pattern_push(p, &r, *now));
        pattern_status_t s = pattern_read(p, *now);
        if (ms == 0) assert(s.match == PATTERN_UNKNOWN);
        unsigned dt = 34 + (ms * 13 + variation * 11) % 35;
        *now += dt;
        ms += dt;
        if (!r.motion) return s;
    }
    assert(0);
    return p->status;
}

static void advance_quiet(pattern_t *p, uint32_t *now, unsigned duration)
{
    detector_reading_t q = sample(QUIET, 0, 0);
    for (unsigned ms = 0; ms < duration; ms += 50) {
        assert(!pattern_push(p, &q, *now));
        *now += 50;
    }
}

static void test_training(void)
{
    pattern_t p;
    uint32_t now = UINT32_MAX - 1000;
    pattern_init(&p, NULL);
    assert(sizeof(p.model) == 200);
    assert(pattern_model_valid(&p.model));
    assert(!pattern_start(&p, PATTERN_UNKNOWN, now));
    assert(pattern_start(&p, PATTERN_HUMAN, now));
    pattern_cancel(&p);
    assert(!p.status.recording && !strcmp(p.status.result, "cancelled"));
    assert(!record(&p, &now, PATTERN_HUMAN, QUIET, 0, false));
    assert(!strcmp(p.status.result, "weak"));
    assert(!record(&p, &now, PATTERN_OBJECT, BLIP, 0, false));
    assert(!record(&p, &now, PATTERN_HUMAN, WALK, 0, true));
    assert(!strcmp(p.status.result, "poor_signal") && !p.status.human_count);
    assert(pattern_start(&p, PATTERN_OBJECT, now));
    for (unsigned i = 0; i <= 8000; i += 250) {
        detector_reading_t r = sample(SWING, i, 0);
        assert(!pattern_push(&p, &r, now + i));
    }
    assert(!strcmp(p.status.result, "poor_signal") && !p.status.object_count);
    now += 9000;
    for (unsigned n = 0; n < 3; ++n)
        assert(record(&p, &now, PATTERN_HUMAN, WALK, n, false));
    assert(infer(&p, &now, WALK, 1, false).match == PATTERN_UNKNOWN);
    for (unsigned n = 0; n < 3; ++n) {
        assert(!p.status.ready);
        assert(record(&p, &now, PATTERN_OBJECT, SWING, n, false));
    }
    assert(p.status.ready && !strcmp(p.status.result, "accepted"));
    assert(pattern_model_valid(&p.model));
    pattern_init(&p, &p.model);
    assert(p.status.ready);
    pattern_status_t s = infer(&p, &now, WALK, 4, false);
    assert(s.match == PATTERN_HUMAN && s.similarity > 0 && s.similarity <= 100);
    /* A new event within the previous result's hold time starts unmatched. */
    s = infer(&p, &now, SWING, 5, false);
    assert(s.match == PATTERN_OBJECT);
    advance_quiet(&p, &now, 1500);
    assert(pattern_read(&p, now).match == PATTERN_OBJECT);
    advance_quiet(&p, &now, 1500);
    assert(pattern_read(&p, now).match == PATTERN_UNKNOWN);
    assert(infer(&p, &now, UNKNOWN, 0, false).match == PATTERN_UNKNOWN);
    assert(infer(&p, &now, BLIP, 0, false).match == PATTERN_UNKNOWN);
    assert(infer(&p, &now, WALK, 0, true).match == PATTERN_UNKNOWN);
    assert(infer(&p, &now, WALK, 1, false).match == PATTERN_HUMAN);
    assert(pattern_read(&p, now + 401).match == PATTERN_UNKNOWN);
    /* One contradictory nearby example suppresses apparent matches. */
    assert(record(&p, &now, PATTERN_OBJECT, WALK, 2, false));
    assert(infer(&p, &now, WALK, 2, false).match == PATTERN_UNKNOWN);
    /* Ring replacement. Both classes now contain nearly identical walks. */
    for (unsigned i = 0; i < 8; ++i)
        assert(record(&p, &now, PATTERN_OBJECT, WALK, i % 4, false));
    assert(p.status.object_count == PATTERN_CAPACITY && p.status.human_count == 3);
    assert(pattern_model_valid(&p.model));
    assert(infer(&p, &now, WALK, 2, false).match == PATTERN_UNKNOWN);
    pattern_model_t bad = p.model;
    bad.examples[0][1].values[5] = 255;
    assert(!pattern_model_valid(&bad));
    bad = p.model;
    bad.next[0] = 7;
    assert(!pattern_model_valid(&bad));
    bad = p.model;
    bad.version++;
    pattern_init(&p, &bad);
    assert(!p.status.ready && p.status.human_count == 0 && p.status.object_count == 0);
    assert(!strcmp(pattern_label_name(PATTERN_UNKNOWN), "unknown"));
    assert(!strcmp(pattern_label_name(PATTERN_HUMAN), "human"));
    assert(!strcmp(pattern_label_name(PATTERN_OBJECT), "object"));
    pattern_reset(&p);
    assert(!p.status.ready && !p.status.recording && !strcmp(p.status.result, "idle"));
}

int main(void)
{
    test_training();
    puts("Pattern tests passed");
    return 0;
}
