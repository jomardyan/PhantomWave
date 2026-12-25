/* cc -std=c99 -O2 -Wall -Wextra -Werror -Ifirmware/src tests/signatures_test.c firmware/src/signatures.c -o signatures_test */
#include "signatures.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static signatures_t s;
static uint32_t now;
static unsigned saves;

enum action { STILL, WAVE, DOUBLE, FAN, FOREIGN, OTHER };

static bool high(enum action kind, unsigned ms)
{
    if (kind == STILL) return false;
    if (kind == FAN) return true;
    if (ms < 450) return true;
    return kind == DOUBLE && ms >= 900 && ms < 1350;
}

static detector_reading_t sensor(enum action kind, unsigned ms)
{
    bool on = high(kind, ms);
    detector_reading_t r = {
        .online = true, .calibrated = true, .quality = 94, .rate_hz = 20,
        .activity = on ? 72 : 10, .threshold = 38,
        .active_bands = on ? (kind == FOREIGN ? 20 : 10) : 0,
        .motion = on && ms >= 150
    };
    for (unsigned i = 0; i < DETECTOR_BANDS; ++i)
        r.bands[i] = on && ((i < r.active_bands) != (kind == OTHER)) ? 82 : 7;
    return r;
}

static signatures_status_t step(detector_reading_t r, unsigned dt)
{
    now += dt;
    if (signatures_push(&s, &r, now)) ++saves;
    return signatures_read(&s, now);
}

static signatures_status_t play(enum action kind, unsigned duration)
{
    for (unsigned t = 0; t < duration; t += 50) step(sensor(kind, t), 50);
    return signatures_read(&s, now);
}

static void teach(int slot, const char *name, enum action kind)
{
    assert(signatures_command(&s, "record", slot, name, now));
    assert(!signatures_command(&s, "clear", slot, name, now));
    assert(!signatures_command(&s, "record", slot, name, now));
    signatures_status_t q = play(STILL, 1500);
    assert(q.busy && !strcmp(q.result, "preparing") && q.progress == 50);
    q = play(STILL, 1500);
    assert(q.busy && !strcmp(q.result, "recording") && q.progress == 0);
    q = play(kind, 8000);
    assert(!q.busy && !q.match && q.progress == 100);
    assert(signatures_model_valid(&s.model));
    if (kind == STILL || (kind == FAN && slot <= 3)) {
        assert(!strcmp(q.result, "weak"));
    } else {
        assert(!strcmp(q.result, "accepted"));
        assert(!strcmp(q.names[slot - 1], name));
    }
}

static void test_commands(void)
{
    signatures_init(&s, NULL);
    assert(signatures_model_valid(&s.model));
    assert(sizeof(s.model) < 2048);
    assert(!signatures_command(&s, "record", 0, "Alpha", now));
    assert(!signatures_command(&s, "record", 7, "Alpha", now));
    assert(!signatures_command(&s, "clear", -1, "", now));
    assert(!signatures_command(&s, "other", 1, "Alpha", now));
    assert(!signatures_command(&s, "cancel", 0, "", now));
    assert(!signatures_command(&s, "record", 1, NULL, now));
    assert(!signatures_command(&s, "record", 1, "", now));
    assert(!signatures_command(&s, "record", 1, " Alpha", now));
    assert(!signatures_command(&s, "record", 1, "Alpha ", now));
    assert(!signatures_command(&s, "record", 1, "A \"label\"", now));
    assert(!signatures_command(&s, "record", 1, "AAAAAAAAAAAAAAAAAAAAA", now));
    assert(signatures_command(&s, "record", 1, "AAAAAAAAAAAAAAAAAAAA", now));
    assert(signatures_command(&s, "cancel", 0, NULL, now));
    assert(!s.status.busy && !strcmp(s.status.result, "cancelled"));
    assert(signatures_command(&s, "record", 1, "Sweep", now));
    play(STILL, 5000);
    step(sensor(STILL, 0), 350);
    assert(!s.status.busy && !strcmp(s.status.result, "poor_signal"));
    assert(signatures_command(&s, "record", 4, "Fan", now));
    play(STILL, 3500);
    detector_reading_t r = sensor(WAVE, 300);
    r.quality = 58;
    step(r, 50);
    assert(!s.status.busy && !strcmp(s.status.result, "poor_signal"));
    teach(1, "Sweep", STILL);
    teach(2, "Pulse", FAN);
    assert(!saves);
}

static void test_gestures(void)
{
    now = UINT32_MAX - 10000u;
    signatures_init(&s, NULL);
    teach(1, "Double_wave-1", DOUBLE);
    teach(1, "Double_wave-1", DOUBLE);
    assert(play(DOUBLE, 2500).match == 0);
    teach(1, "Double_wave-1", DOUBLE);
    assert(saves == 3 && s.status.counts[0] == 3);
    assert(!signatures_command(&s, "record", 2, "Double_wave-1", now));
    assert(!signatures_command(&s, "record", 1, "Another", now));
    assert(play(WAVE, 2500).match == 0);
    signatures_status_t q = play(DOUBLE, 2500);
    assert(q.match == 1 && q.sequence == 1 && !q.muted && q.similarity >= 90);
    assert(!signatures_read(&s, now + 500).match);
    assert(!play(STILL, 3300).match);
    assert(s.status.sequence == 1);
    for (unsigned t = 0; t < 2500; t += 40) q = step(sensor(DOUBLE, t), 40);
    assert(q.match == 1 && q.sequence == 2);
    signatures_model_t saved = s.model;
    signatures_init(&s, &saved);
    assert(play(DOUBLE, 2500).match == 1);
    teach(1, "Double_wave-1", DOUBLE);
    assert(s.model.next[0] == 1 && s.model.counts[0] == 3);
    assert(signatures_command(&s, "clear", 1, NULL, now));
    assert(!s.status.counts[0] && !s.status.names[0][0]);
    assert(play(DOUBLE, 2500).match == 0);
    saved.examples[0][0].bands[1] = 105;
    assert(!signatures_model_valid(&saved));
    signatures_init(&s, &saved);
    assert(!s.status.counts[0]);
    saved.examples[0][0].bands[1] = 60;
    saved.names[0][0] = '"';
    assert(!signatures_model_valid(&saved));
}

static void test_filter(void)
{
    signatures_init(&s, NULL);
    assert(play(WAVE, 350).alert);
    for (int i = 0; i < 3; ++i) teach(4, "Door", WAVE);
    signatures_status_t q;
    for (unsigned t = 0; t < 1700; t += 50) {
        q = step(sensor(WAVE, t), 50);
        assert(!q.alert);
    }
    assert(q.muted && q.match == 4 && q.suppressed == 1 && q.sequence == 1);
    q = play(FOREIGN, 1700);
    assert(q.alert && !q.muted && q.suppressed == 1);
    assert(!play(STILL, 2000).alert);
    q = play(OTHER, 1700);
    assert(q.alert && !q.match);
    play(STILL, 3000);
    for (int i = 0; i < 3; ++i) teach(3, "Duplicate", WAVE);
    q = play(WAVE, 1700);
    assert(!q.match && q.alert && !q.muted);
    detector_reading_t weak = sensor(WAVE, 300);
    weak.quality = 52;
    q = step(weak, 50);
    assert(q.alert && !q.match);
    for (int i = 0; i < 3; ++i) teach(5, "Fan", FAN);
    for (unsigned t = 0; t < 9100; t += 50) {
        q = step(sensor(FAN, t), 50);
        assert(!q.alert);
    }
    assert(q.match == 5 && q.muted && q.suppressed == 2);
    q = play(STILL, 1400);
    assert(!q.alert && q.suppressed == 2);
    assert(signatures_command(&s, "clear", 5, NULL, now));
    q = play(FAN, 4600);
    assert(q.alert && !q.muted);
}

int main(void)
{
    test_commands();
    test_gestures();
    test_filter();
    printf("Signatures tests passed (%zu-byte model / %zu bytes total)\n", sizeof(s.model), sizeof(s));
    return 0;
}
