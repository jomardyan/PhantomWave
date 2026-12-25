#include "detector.h"

#include <math.h>
#include <string.h>

#define MIN_FRAME_MS 20u
#define STALE_MS 1200u
#define MIN_RATE 4.0f
#define MIN_CALIBRATION_SAMPLES 96u
#define SETTLE_MS 2000u
#define GAP_MS 300u
#define MIN_ACTIVE_BANDS 3u

static uint8_t percent(float n)
{
    if (n <= 0.0f) return 0;
    if (n >= 100.0f) return 100;
    return (uint8_t)(n + 0.5f);
}

void detector_configure(detector_t *d, uint8_t sensitivity, uint32_t hold_seconds)
{
    if (sensitivity < 1) sensitivity = 1;
    if (sensitivity > 100) sensitivity = 100;
    if (hold_seconds < 5) hold_seconds = 5;
    if (hold_seconds > 120) hold_seconds = 120;
    d->hold_ms = hold_seconds * 1000u;
    d->output.threshold = 70 - sensitivity / 2;
}

void detector_init(detector_t *d, uint8_t sensitivity, uint32_t hold_seconds)
{
    memset(d, 0, sizeof(*d));
    detector_configure(d, sensitivity, hold_seconds);
}

void detector_calibrate(detector_t *d)
{
    uint8_t threshold = d->output.threshold;
    uint32_t hold_ms = d->hold_ms;
    memset(d, 0, sizeof(*d));
    d->output.threshold = threshold;
    d->hold_ms = hold_ms;
}

static float magnitude(const int8_t *iq, unsigned bin)
{
    int im = iq[2 * bin], re = iq[2 * bin + 1];
    return sqrtf((float)(im * im + re * re));
}

/* The radio adapter supplies 20 MHz carriers ordered 0..31, -32..-1.
 * Pair adjacent carriers -25..-2 and +2..+25, excluding DC, edge carriers
 * and the possibly corrupt first word even on packets that report it valid.
 * Ignore absolute phase. Trim both tails of the per-frame mean to limit
 * the influence of a changing carrier on the shared normalization gain. */
static bool profile(const int8_t *iq, size_t len, float *bands)
{
    if (!iq || len < 128) return false;
    float total = 0.0f;
    unsigned usable = 0;
    float low = 256, second_low = 256, high = 0, second_high = 0;
    for (unsigned i = 0; i < DETECTOR_BANDS; ++i) {
        unsigned bin = i < 12 ? 39 + i * 2 : 2 + (i - 12) * 2;
        bands[i] = 0.5f * (magnitude(iq, bin) + magnitude(iq, bin + 1));
        if (bands[i] > 0) ++usable;
        total += bands[i];
        if (bands[i] <= low) { second_low = low; low = bands[i]; }
        else if (bands[i] < second_low) second_low = bands[i];
        if (bands[i] >= high) { second_high = high; high = bands[i]; }
        else if (bands[i] > second_high) second_high = bands[i];
    }
    total -= low + second_low + high + second_high;
    if (usable < 18 || total < 2.0f * (DETECTOR_BANDS - 4)) return false;
    float gain = (DETECTOR_BANDS - 4) / total;
    for (unsigned i = 0; i < DETECTOR_BANDS; ++i) bands[i] *= gain;
    return true;
}

static float median3(float a, float b, float c)
{
    if (a > b) { float t = a; a = b; b = t; }
    return c < a ? a : (c > b ? b : c);
}

/* Changes in a deep notch can still vary the frame gain. Use the median
 * ratio across non-faded bands to cancel common gain before comparing
 * profiles. Sorting at most 24 floats keeps the memory footprint bounded. */
static float relative_gain(const float *a, const float *b)
{
    float ratios[DETECTOR_BANDS];
    unsigned n = 0;
    for (unsigned i = 0; i < DETECTOR_BANDS; ++i) {
        if (b[i] < 0.05f) continue;
        float ratio = a[i] / b[i];
        unsigned j = n++;
        while (j && ratios[j-1] > ratio) {
            ratios[j] = ratios[j-1];
            --j;
        }
        ratios[j] = ratio;
    }
    if (n < DETECTOR_BANDS / 2) return 1.0f;
    return 0.5f * (ratios[(n-1)/2] + ratios[n/2]);
}

/* Trim the two strongest residuals. This leaves 22 bands for the decision
 * while retaining all 24 original scores for the spectrum display. */
static float distance(const float *a, const float *b, float *fit)
{
    float gain = relative_gain(a, b);
    if (fit) *fit = gain;
    float energy = 0, high = 0, second = 0;
    for (unsigned i = 0; i < DETECTOR_BANDS; ++i) {
        float delta = fabsf(a[i] - gain * b[i]);
        if (delta > high) { float old = high; high = delta; delta = old; }
        if (delta > second) { float old = second; second = delta; delta = old; }
        energy += delta * delta;
    }
    return sqrtf(energy / (DETECTOR_BANDS - 2));
}

/* A median rejects isolated corrupted frames. The difference between two
 * time-based low-pass filters measures motion without latching on a new,
 * stable channel. The fixed baseline is used separately for scene changes. */
static void filter_frame(detector_t *d, const float *bands, uint32_t dt)
{
    float fast = dt / (85.0f + dt), slow = dt / (650.0f + dt);
    for (unsigned i = 0; i < DETECTOR_BANDS; ++i) {
        if (!d->sample_count || dt > GAP_MS) {
            d->fast[i] = d->slow[i] = d->previous[i] = d->older[i] = bands[i];
        }
        float m = median3(bands[i], d->previous[i], d->older[i]);
        d->older[i] = d->previous[i];
        d->previous[i] = bands[i];
        d->fast[i] += fast * (m - d->fast[i]);
        d->slow[i] += slow * (m - d->slow[i]);
    }
}

/* Never learn a sustained disruption as the quiet-room noise floor. Use an
 * absolute guard until enough samples exist to estimate the local variance.
 * Small, short disturbances simply skip a few baseline observations. A
 * displaced channel must settle and establish a new reference. */
static bool contaminated(const detector_t *d, float energy)
{
    if (energy > 0.10f) return true;
    if (d->noise_count < 20) return false;
    float sigma = sqrtf(fmaxf(0, d->noise_m2) / (d->noise_count - 1));
    if (energy > fmaxf(0.045f, d->noise_mean + 6.0f * sigma)) return true;
    return distance(d->fast, d->baseline, NULL) >
           fmaxf(0.10f, 5.0f * d->noise_mean + 6.0f * sigma);
}

static void learn(detector_t *d, uint32_t elapsed, uint32_t dt, float energy)
{
    detector_reading_t *out = &d->output;
    if (elapsed >= SETTLE_MS && contaminated(d, energy)) {
        d->rejected_ms += dt;
        if (d->rejected_ms >= 150) d->recovery_ms = SETTLE_MS;
        if (d->rejected_ms >= 400) {
            d->sample_count = d->noise_count = d->rejected_ms = 0;
            d->noise_mean = d->noise_m2 = 0;
            memset(d->baseline, 0, sizeof(d->baseline));
            out->progress = out->calibration_samples = 0;
        }
        return;
    }
    /* Each accepted frame cancels an equal duration of rejection. Periodic
     * interference can alternate across the guard without a clean interval. */
    d->rejected_ms = dt < d->rejected_ms ? d->rejected_ms - dt : 0;
    d->recovery_ms = dt < d->recovery_ms ? d->recovery_ms - dt : 0;
    ++d->sample_count;
    out->calibration_samples = d->sample_count < UINT16_MAX ?
                               (uint16_t)d->sample_count : UINT16_MAX;
    unsigned elapsed_pct = elapsed * 100u / DETECTOR_CALIBRATION_MS;
    unsigned sample_pct = d->sample_count * 100u / MIN_CALIBRATION_SAMPLES;
    unsigned progress = elapsed_pct < sample_pct ? elapsed_pct : sample_pct;
    out->progress = progress < 100 ? (uint8_t)progress : 99;
    if (elapsed < SETTLE_MS) return;

    /* Welford variance for the quiet-room motion level; no sample buffer. */
    ++d->noise_count;
    float delta = energy - d->noise_mean;
    d->noise_mean += delta / d->noise_count;
    d->noise_m2 += delta * (energy - d->noise_mean);
    for (unsigned i = 0; i < DETECTOR_BANDS; ++i) {
        d->baseline[i] += (d->fast[i] - d->baseline[i]) / d->noise_count;
    }
    if (progress < 100 || d->noise_count < 2 || d->recovery_ms) return;

    /* The floor prevents quantization on an unusually quiet link from
     * amplifying a single least-significant bit into a motion event. */
    float sigma = sqrtf(fmaxf(0, d->noise_m2) / (d->noise_count - 1));
    d->noise_scale = fmaxf(0.005f, sigma + 0.20f * d->noise_mean);
    out->calibrated = true;
    out->progress = 100;
}

static uint8_t score(const detector_t *d, float x)
{
    return percent(8.0f + 8.0f * (x - d->noise_mean) / d->noise_scale);
}

static void detect(detector_t *d, uint32_t now, uint32_t dt, float energy, float gain)
{
    detector_reading_t *out = &d->output;
    out->active_bands = 0;
    unsigned sustaining = 0;
    for (unsigned i = 0; i < DETECTOR_BANDS; ++i) {
        out->bands[i] = score(d, fabsf(d->fast[i] - gain * d->slow[i]));
        if (out->bands[i] >= out->threshold) ++out->active_bands;
        if (out->bands[i] >= 0.65f * out->threshold) ++sustaining;
    }
    out->activity = score(d, energy);

    /* Require sustained activity, then release at a lower threshold. */
    if (out->activity >= out->threshold && out->active_bands >= MIN_ACTIVE_BANDS) {
        if (d->trip_count) d->trip_ms += dt;
        if (++d->trip_count >= 3 && d->trip_ms >= 120) out->motion = true;
    } else {
        d->trip_ms = d->trip_count = 0;
    }
    if (out->motion && (out->activity < 0.65f * out->threshold ||
                        sustaining < MIN_ACTIVE_BANDS)) {
        d->quiet_ms += dt;
        if (d->quiet_ms >= 700) out->motion = false;
    } else {
        d->quiet_ms = 0;
    }
    if (out->motion) {
        d->last_motion_ms = now;
        out->presence = true;
    } else if (now - d->last_motion_ms >= d->hold_ms) {
        out->presence = false;
    }

    float drift = distance(d->slow, d->baseline, NULL);
    float limit = fmaxf(0.05f, 2.0f * d->noise_mean + 4.0f * d->noise_scale);
    limit *= out->threshold / 38.0f;
    out->scene_score = percent(50.0f * drift / limit);
    bool different = out->changed ? drift < 0.65f * limit : drift >= limit;
    if (different && !out->motion && out->activity < out->threshold) {
        d->change_ms += dt;
        if (d->change_ms >= 3000) {
            out->changed = !out->changed;
            d->change_ms = 0;
        }
    } else {
        d->change_ms = 0;
    }
}

bool detector_push(detector_t *d, const int8_t *iq, size_t len,
                   bool first_word_invalid, uint32_t now_ms)
{
    (void)first_word_invalid; /* profile() never reads the first word. */
    uint32_t dt = now_ms - d->last_ms;
    if (d->have_sample && dt < MIN_FRAME_MS) return false;
    float bands[DETECTOR_BANDS];
    if (!profile(iq, len, bands)) return false;

    if (d->have_sample && dt > STALE_MS) detector_calibrate(d);
    if (!d->have_sample) {
        d->have_sample = true;
        d->rate_start_ms = now_ms;
        d->output.online = true;
        dt = 0;
    } else {
        ++d->rate_count;
        if (dt > d->gap_ms) d->gap_ms = dt;
        uint32_t span = now_ms - d->rate_start_ms;
        if (span >= 1000) {
            float rate = d->rate_count * 1000.0f / span;
            if (rate < MIN_RATE) {
                detector_calibrate(d);
                d->have_sample = true;
            }
            d->output.online = rate >= MIN_RATE;
            d->output.rate_hz = rate;
            d->rate_start_ms = now_ms;
            d->rate_count = 0;
            d->previous_gap_ms = d->gap_ms;
            d->gap_ms = 0;
        }
    }
    d->last_ms = now_ms;
    d->output.gap_reset = dt > GAP_MS;
    if (!d->output.online) return true;
    if (dt > GAP_MS) {
        /* Missing time is never evidence for motion, its release, or a scene
         * change. Re-seed temporal filters without forgetting a good baseline. */
        d->trip_count = d->trip_ms = d->quiet_ms = d->change_ms = 0;
        d->output.motion = false;
    }
    if (!d->sample_count) d->baseline_start_ms = now_ms;
    filter_frame(d, bands, dt);
    float gain, energy = distance(d->fast, d->slow, &gain);
    if (d->output.calibrated) detect(d, now_ms, dt > GAP_MS ? 0 : dt, energy, gain);
    else learn(d, now_ms - d->baseline_start_ms, dt, energy);
    return true;
}

detector_reading_t detector_read(const detector_t *d, uint32_t now_ms)
{
    if (!d->have_sample || now_ms - d->last_ms > STALE_MS) {
        detector_reading_t stale = {.threshold = d->output.threshold, .unstable = true,
                                    .gap_reset = d->have_sample};
        return stale;
    }
    detector_reading_t out = d->output;
    /* A high average packet rate can mask gaps between bursts. Rate, worst
     * recent gap and baseline noise each cap the grade independently. */
    uint32_t gap = now_ms - d->last_ms;
    if (gap > GAP_MS) {
        out.gap_reset = true;
        out.motion = false;
        out.activity = out.active_bands = 0;
        memset(out.bands, 0, sizeof(out.bands));
    }
    if (gap < d->gap_ms) gap = d->gap_ms;
    if (gap < d->previous_gap_ms) gap = d->previous_gap_ms;
    float quality = out.online ? fminf(100.0f, out.rate_hz * (100.0f / 18.0f)) : 0;
    if (gap > 150) quality = fminf(quality, 15000.0f / gap);
    if (d->recovery_ms) quality = fminf(quality, 35.0f);
    if (out.calibrated) {
        float noise = d->noise_mean + d->noise_scale;
        if (noise > 0.035f) quality = fminf(quality, 3.5f / noise);
    }
    out.quality = percent(quality);
    out.unstable = out.quality < 50 || gap > GAP_MS;
    return out;
}
