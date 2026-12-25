/* Host regression tests. From the project root:
 * cc -std=c99 -O2 -Wall -Wextra -Werror -Ifirmware/src tests/detector_test.c \
 *    firmware/src/detector.c -lm -o detector_test && ./detector_test
 * These waveforms exercise the algorithm; they are not measurements of accuracy. */
#include "detector.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void make_frame(int8_t *iq, int slope)
{
    memset(iq, 0, 128);
    for (unsigned j = 2; j <= 25; ++j) {
        iq[2 * j + 1] = (int8_t)(50 + slope);
        iq[2 * (64 - j) + 1] = (int8_t)(50 - slope);
    }
}

static detector_reading_t feed(detector_t *d, uint32_t now, int slope)
{
    int8_t iq[128];
    make_frame(iq, slope);
    assert(detector_push(d, iq, sizeof(iq), true, now));
    detector_reading_t out = detector_read(d, now);
    assert(out.activity <= 100 && out.progress <= 100);
    assert(out.quality <= 100 && out.scene_score <= 100);
    assert(out.active_bands <= DETECTOR_BANDS);
    for (unsigned k = 0; k < DETECTOR_BANDS; ++k) assert(out.bands[k] <= 100);
    return out;
}

static uint32_t calibrate(detector_t *d, uint32_t start)
{
    for (unsigned t = 0; t <= DETECTOR_CALIBRATION_MS; t += 50) {
        detector_reading_t out = feed(d, start + t, 0);
        assert(out.online && !out.motion && !out.presence && !out.changed);
        assert(out.progress == t * 100u / DETECTOR_CALIBRATION_MS);
        assert(out.calibrated == (t == DETECTOR_CALIBRATION_MS));
        assert(out.calibration_samples == 1 + t / 50);
        if (t >= 1000) {
            assert(out.rate_hz == 20.0f && out.quality == 100 && !out.unstable);
        }
    }
    return start + DETECTOR_CALIBRATION_MS;
}

static void test_input_and_gaps(void)
{
    detector_t d;
    detector_init(&d, 65, 30);
    int8_t iq[128];
    make_frame(iq, 0);
    assert(!detector_push(&d, NULL, 128, false, 0));
    assert(!detector_push(&d, iq, 120, true, 0));
    memset(iq, 0, 128);
    assert(!detector_push(&d, iq, 128, false, 0));
    iq[8] = 100;
    assert(!detector_push(&d, iq, 128, false, 0));
    assert(!detector_read(&d, 0).online);
    uint32_t t = calibrate(&d, UINT32_MAX - 6000u);
    make_frame(iq, 0);
    assert(!detector_push(&d, iq, 128, false, t + 5));
    for (int i = 0; i < 10; ++i) assert(feed(&d, t += 50, 15).online);
    assert(detector_read(&d, t).motion);
    detector_reading_t paused = detector_read(&d, t + 301);
    assert(paused.gap_reset && paused.unstable && !paused.motion && paused.online);
    assert(!paused.active_bands && !paused.activity && paused.presence);
    t += 1201;
    detector_reading_t lost = detector_read(&d, t);
    assert(!lost.online && !lost.motion && !lost.changed && !lost.presence);
    assert(lost.activity == 0 && lost.rate_hz == 0 && lost.threshold == 38);
    assert(!lost.quality && lost.unstable && !lost.active_bands && !lost.scene_score);
    assert(feed(&d, t, 0).progress == 0);
    for (int i = 0; i < 100; ++i) {
        detector_reading_t sparse = feed(&d, t += 500, 5);
        assert(!sparse.calibrated && !sparse.motion);
        if (i > 1) assert(!sparse.online && sparse.rate_hz == 2.0f);
    }
    for (int i = 0; i < 200; ++i) feed(&d, t += 200, 0);
    assert(detector_read(&d, t).calibrated && detector_read(&d, t).rate_hz == 5.0f);
    assert(detector_read(&d, t).unstable && detector_read(&d, t).quality < 50);
}

static void test_invariance(void)
{
    detector_t d;
    detector_init(&d, 65, 30);
    uint32_t t = calibrate(&d, 0);
    for (unsigned i = 0; i < 300; ++i) {
        int8_t iq[256];
        make_frame(iq, i == 150 ? 35 : 0); /* one bad frame */
        for (int j = 0; j < 64; ++j) {
            if (i % 3 == 0) { /* global phase rotation */
                iq[2 * j] = iq[2 * j + 1];
                iq[2 * j + 1] = 0;
            } else if (i % 3 == 1) {
                iq[2 * j + 1] *= 2; /* gain shift */
            }
        }
        memset(iq, (int)i, 4);
        memset(iq + 128, (int)i, 128);
        assert(detector_push(&d, iq, sizeof(iq), (i % 2) != 0, t += 50));
        detector_reading_t out = detector_read(&d, t);
        assert(!out.motion && !out.changed && !out.presence && out.activity == 8);
    }
}

static void test_motion_and_scene(void)
{
    detector_t d;
    detector_init(&d, 65, 5);
    uint32_t t = calibrate(&d, UINT32_MAX - 12250u);
    for (unsigned n = 0; n < 20; ++n) {
        detector_reading_t out = feed(&d, t += 50, 10);
        if (n < 4) assert(!out.motion);
        if (n >= 5) assert(out.motion && out.presence && out.bands[0] > 38);
        if (n >= 8) assert(out.active_bands == DETECTOR_BANDS && out.scene_score >= 50);
        assert(!out.changed);
    }
    while (detector_read(&d, t).motion) {
        feed(&d, t += 50, 10);
        assert(t < 4000);
    }
    assert(detector_read(&d, t).presence);
    for (unsigned i = 0; i < 110; i++) {
        detector_reading_t out = feed(&d, t += 50, 10);
        assert(!out.motion);
        if (i < 55) assert(!out.changed);
        if (i >= 60) assert(out.changed && out.scene_score >= 50 && !out.active_bands);
        assert(out.presence == (i < 98));
    }
    for (unsigned i = 0; i < 180; ++i) feed(&d, t += 50, 0);
    assert(!detector_read(&d, t).changed && detector_read(&d, t).scene_score < 32);
    detector_calibrate(&d);
    detector_reading_t reset = detector_read(&d, t);
    assert(!reset.online && !reset.calibrated && reset.progress == 0);
    assert(reset.threshold == 38 && !reset.calibration_samples && reset.unstable);
}

static void test_sensitivity(void)
{
    detector_t low;
    detector_init(&low, 0, 0);
    uint32_t t = calibrate(&low, 0);
    detector_t high = low;
    detector_configure(&high, 250, 500);
    assert(detector_read(&high, t).threshold == 20);
    assert(detector_read(&low, t).threshold == 70);
    bool tripped = false;
    for (int i = 0; i < 30; ++i) {
        t += 50;
        detector_reading_t a = feed(&low, t, 2), b = feed(&high, t, 2);
        assert(!a.motion && a.activity == b.activity);
        tripped |= b.motion;
    }
    assert(tripped);
}

static void test_noisy_multipath(void)
{
    /* A fixed direct path and a delayed reflection. Change the reflection's
     * phase only while moving. Apply fresh phase, gain, timing jitter and
     * ADC noise to the entire trace, including the calibration interval. */
    detector_t d;
    detector_init(&d, 65, 30);
    uint32_t t = 0, seed = 43;
    unsigned motion_frames = 0;
    for (unsigned frame = 0; frame < 1100; ++frame) {
        int8_t iq[128];
        t += 41 + frame * 7 % 19;
        double phase = frame * 0.73, gain = 0.85 + (frame % 7) * 0.05;
        bool moving = frame >= 700 && frame < 800;
        double shift = moving ? 2.0 * sin(frame * 0.35) : 0;
        for (int j = 0; j < 64; ++j) {
            double path = phase + 0.092 * (j < 32 ? j : j - 64) + shift;
            seed = 1664525u * seed + 1013904223u;
            int n1 = (int)(seed >> 30) - 2, n2 = (int)(seed >> 26 & 3) - 2;
            iq[2 * j] = (int8_t)(gain * (45 * sin(phase) + 10 * sin(path)) + n1);
            iq[2 * j + 1] = (int8_t)(gain * (45 * cos(phase) + 10 * cos(path)) + n2);
        }
        assert(detector_push(&d, iq, sizeof(iq), false, t));
        detector_reading_t out = detector_read(&d, t);
        if (frame < 700) assert(!out.motion && !out.presence && !out.changed);
        if (moving && out.motion) ++motion_frames;
        if (frame >= 900) assert(out.presence && !out.motion && !out.changed);
    }
    assert(motion_frames > 80);
}

static void test_narrow_interference(void)
{
    detector_t d;
    detector_init(&d, 65, 30);
    uint32_t t = calibrate(&d, 0);
    bool localized = false;
    /* A repeated fault in two of the carriers must not rescale all other
     * bands, trigger motion, or eventually turn into a static scene change. */
    for (unsigned j = 0; j < 260; ++j) {
        int8_t iq[128];
        make_frame(iq, 0);
        iq[2 * 3 + 1] = j < 150 || (j / 5) % 2 ? 127 : 0;
        iq[2 * 16 + 1] = 4;
        assert(detector_push(&d, iq, sizeof(iq), false, t += 50));
        detector_reading_t out = detector_read(&d, t);
        assert(out.quality == 100 && out.active_bands <= 2);
        assert(!out.motion && !out.presence && !out.changed);
        assert(out.scene_score == 0 && out.activity == 8);
        localized |= out.active_bands == 2;
    }
    assert(localized);
}

static void test_deep_fade(void)
{
    /* A narrow fade moving across the extremes of a non-flat channel can
     * change the normalization gain even when the frame mean is trimmed. */
    detector_t d;
    detector_init(&d, 65, 30);
    uint32_t t = 0;
    for (unsigned j = 0; j < 500; ++j) {
        int8_t iq[128];
        make_frame(iq, 35);
        if (j > 245) iq[2 * 60 + 1] = 127;
        assert(detector_push(&d, iq, sizeof(iq), false, t += 50));
        detector_reading_t out = detector_read(&d, t);
        if (j > 245) {
            assert(out.calibrated && !out.motion && !out.changed);
            assert(out.active_bands <= 1);
        }
    }
}

static void test_calibration_recovery(void)
{
    detector_t d;
    detector_init(&d, 65, 30);
    uint32_t t = UINT32_MAX - 10000u;
    detector_reading_t out;
    for (int i = 0; i < 120; ++i) out = feed(&d, t += 50, 0);
    assert(out.progress > 45 && !out.unstable);
    bool warned = false, restarted = false;
    for (int i = 0; i < 240; ++i) {
        out = feed(&d, t += 50, (i / 6) % 2 ? 16 : -16);
        warned |= out.unstable && out.quality < 50;
        restarted |= out.calibration_samples == 0 && out.progress == 0;
        assert(!out.calibrated && !out.motion && !out.changed);
    }
    assert(warned && restarted);
    /* Waiting for a quiet room should suffice without a manual reset. */
    for (int i = 0; i < 330; ++i) out = feed(&d, t += 50, 0);
    assert(out.calibrated && !out.unstable && out.quality == 100);
    assert(out.calibration_samples >= 96 && !out.changed && !out.motion);
    for (int i = 0; i < 10; ++i) out = feed(&d, t += 50, 10);
    assert(out.motion && out.presence);
}

static void test_bursts(void)
{
    detector_t d;
    detector_init(&d, 65, 30);
    uint32_t t = calibrate(&d, 0);
    detector_reading_t out;
    for (int i = 0; i < 3; ++i) {
        out = feed(&d, t += 50, 10);
        assert(!out.motion);
    }
    /* A gap must not complete an unfinished motion streak. A high-rate
     * burst after the gap must not immediately hide the irregular cadence. */
    out = detector_read(&d, t + 400);
    assert(out.unstable && out.quality < 50 && out.online && out.gap_reset);
    out = feed(&d, t += 400, 10);
    assert(out.calibrated && !out.motion && !out.presence && out.gap_reset);
    for (int i = 0; i < 26; ++i) {
        out = feed(&d, t += 20, 10);
        assert(out.quality < 50 && out.unstable && !out.motion && !out.changed && !out.gap_reset);
    }
    assert(out.rate_hz >= 20);
    for (int i = 0; i < 45; ++i) out = feed(&d, t += 50, 10);
    assert(!out.unstable && out.quality == 100 && !out.changed);
    for (int i = 0; i < 6; ++i) out = feed(&d, t += 50, 10);
    assert(out.changed && !out.motion && !out.presence);
}

int main(void)
{
    test_input_and_gaps();
    test_invariance();
    test_motion_and_scene();
    test_sensitivity();
    test_noisy_multipath();
    test_narrow_interference();
    test_deep_fade();
    test_calibration_recovery();
    test_bursts();
    puts("Detector tests passed");
    return 0;
}
