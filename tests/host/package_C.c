#include <math.h>
#include <stdint.h>
#include <string.h>
#include "dsp.h"
#include "test.h"

enum { capture_frames = 24101 };
static int16_t samples[capture_frames * AVAS_CHANNELS];
static const double tau = 6.2831853071795864769;

static void tone(double hz, double peak, int right_sign)
{
    for (size_t i = 0; i < capture_frames; ++i) {
        int16_t value = (int16_t)lround(peak * 32768.0 * sin(tau * hz * i / AVAS_RATE));
        samples[AVAS_CHANNELS * i] = value;
        samples[AVAS_CHANNELS * i + 1] = (int16_t)(right_sign * value);
    }
}

static int expect_tone(const avas_measurement *result, double hz, int band, double dbfs)
{
    CHECK(fabs(result->pitch_hz - hz) < 0.15);
    CHECK(fabs(result->rms_dbfs - dbfs) < 0.05);
    CHECK(fabs(result->band_dbfs[band] - dbfs) < 0.05);
    for (int i = 0; i < AVAS_BANDS; ++i)
        if (i != band)
            CHECK(result->band_dbfs[i] < dbfs - 30.0);
    return 0;
}

static int silence_and_noise(void)
{
    avas_measurement result;
    memset(samples, 0, sizeof samples);
    CHECK(avas_measure(samples, capture_frames, &result) == 0);
    CHECK(isnan(result.pitch_hz));
    CHECK(result.rms_dbfs == -INFINITY);
    for (int i = 0; i < AVAS_BANDS; ++i)
        CHECK(result.band_dbfs[i] == -INFINITY);

    uint32_t random = 1;
    for (size_t i = 0; i < capture_frames * AVAS_CHANNELS; ++i) {
        random = random * UINT32_C(1664525) + UINT32_C(1013904223);
        samples[i] = (int16_t)((int)(random >> 16) - 32768);
    }
    CHECK(avas_measure(samples, capture_frames, &result) == 0);
    CHECK(isnan(result.pitch_hz));
    CHECK(fabs(result.rms_dbfs - 10.0 * log10(2.0 / 3.0)) < 0.1);
    CHECK(result.band_dbfs[17] < result.band_dbfs[27]);

    for (size_t i = 0; i < capture_frames * AVAS_CHANNELS; ++i)
        samples[i] = 8192;
    CHECK(avas_measure(samples, capture_frames, &result) == 0);
    CHECK(isnan(result.pitch_hz));
    CHECK(fabs(result.rms_dbfs - 10.0 * log10(0.125)) < 0.001);
    for (int i = 0; i < AVAS_BANDS; ++i)
        CHECK(result.band_dbfs[i] == -INFINITY);
    return 0;
}

static int speed_steps(void)
{
    avas_measurement slow, fast;
    tone(400.3, 0.25, 1);
    CHECK(avas_measure(samples, capture_frames, &slow) == 0);
    CHECK(expect_tone(&slow, 400.3, 13, 20.0 * log10(0.25)) == 0);

    tone(460.345, 0.125, -1);
    CHECK(avas_measure(samples, capture_frames, &fast) == 0);
    CHECK(expect_tone(&fast, 460.345, 14, 20.0 * log10(0.125)) == 0);
    CHECK(fabs(fast.rms_dbfs - slow.rms_dbfs + 6.0206) < 0.05);
    CHECK(fabs(avas_pitch_slope(slow.pitch_hz, fast.pitch_hz, 5.0, 20.0) - 1.0) < 0.005);

    tone(1000.7, 0.25, 0);
    CHECK(avas_measure(samples, capture_frames, &fast) == 0);
    CHECK(expect_tone(&fast, 1000.7, 17, 10.0 * log10(0.25 * 0.25 / 2.0)) == 0);
    return 0;
}

static int invalid_inputs(void)
{
    avas_measurement result;
    CHECK(avas_measure(NULL, capture_frames, &result) != 0);
    CHECK(avas_measure(samples, 0, &result) != 0);
    CHECK(avas_measure(samples, capture_frames, NULL) != 0);
    CHECK(avas_measure(samples, SIZE_MAX, &result) != 0);
    CHECK(avas_measure(samples, 1, &result) == 0);
    CHECK(isnan(result.pitch_hz));
    CHECK(isnan(avas_pitch_slope(400.0, 450.0, 5.0, 5.0)));
    CHECK(isnan(avas_pitch_slope(0.0, 450.0, 5.0, 20.0)));
    CHECK(isnan(avas_pitch_slope(400.0, INFINITY, 5.0, 20.0)));
    CHECK(isnan(avas_pitch_slope(400.0, 450.0, 5.0, NAN)));
    CHECK(fabs(avas_pitch_slope(500.0, 400.0, 20.0, 5.0) - 4.0 / 3.0) < 0.001);
    return 0;
}

int package_C(void)
{
    CHECK(silence_and_noise() == 0);
    CHECK(speed_steps() == 0);
    CHECK(invalid_inputs() == 0);
    return 0;
}
