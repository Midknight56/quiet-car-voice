#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "dsp.h"

typedef struct { double real, imaginary; } fft_bin;
static const double tau = 6.2831853071795864769;

static void fft(fft_bin *bins, size_t length)
{
    size_t reverse = 0;
    for (size_t i = 1; i < length; ++i) {
        size_t bit = length / 2;
        while (reverse & bit) {
            reverse ^= bit;
            bit /= 2;
        }
        reverse ^= bit;
        if (reverse > i) {
            fft_bin swap = bins[i];
            bins[i] = bins[reverse];
            bins[reverse] = swap;
        }
    }

    for (size_t span = 2; span <= length; span *= 2) {
        size_t half = span / 2;
        for (size_t j = 0; j < half; ++j) {
            double real = cos(tau * j / span);
            double imaginary = -sin(tau * j / span);
            for (size_t i = j; i < length; i += span) {
                fft_bin upper = bins[i + half];
                fft_bin lower = bins[i];
                double r = real * upper.real - imaginary * upper.imaginary;
                double q = imaginary * upper.real + real * upper.imaginary;
                bins[i] = (fft_bin){lower.real + r, lower.imaginary + q};
                bins[i + half] = (fft_bin){lower.real - r, lower.imaginary - q};
            }
        }
    }
}

static double dbfs(double power)
{
    return power > 0.0 ? 10.0 * log10(power) : -INFINITY;
}

static double estimate_pitch(const double *power, size_t last, double step)
{
    size_t peak = 0;
    double total = 0;
    for (size_t i = 1; i <= last; ++i) {
        total += power[i];
        if (i >= 2 && power[i] > power[peak])
            peak = i;
    }
    if (peak == 0 || power[peak] < 0.01 * total)
        return NAN;

    /* Require a narrow peak above the nearby floor. Skip the window's main lobe. */
    size_t start = peak > 24 ? peak - 24 : 1;
    size_t end = peak + 24 < last ? peak + 24 : last;
    double floor = 0;
    size_t count = 0;
    for (size_t i = start; i <= end; ++i) {
        if (i + 4 < peak || i > peak + 4) {
            floor += power[i];
            ++count;
        }
    }
    if (count == 0 || power[peak] * count < 12.0 * floor)
        return NAN;

    double offset = 0.0;
    if (peak < last && power[peak - 1] > 0.0 && power[peak + 1] > 0.0) {
        double left = log(power[peak - 1]);
        double center = log(power[peak]);
        double right = log(power[peak + 1]);
        double curve = left - 2.0 * center + right;
        if (curve < 0.0)
            offset = fmax(-0.5, fmin(0.5, 0.5 * (left - right) / curve));
    }
    return (peak + offset) * step;
}

int avas_measure(const int16_t *samples, size_t frames, avas_measurement *out)
{
    if (!samples || !out || !frames || frames > SIZE_MAX / sizeof(fft_bin) / 4)
        return -1;

    double mean[AVAS_CHANNELS] = {0};
    double energy = 0.0;
    for (size_t i = 0; i < frames; ++i) {
        for (size_t ch = 0; ch < AVAS_CHANNELS; ++ch) {
            double sample = samples[i * AVAS_CHANNELS + ch] / 32768.0;
            mean[ch] += sample;
            energy += sample * sample;
        }
    }
    avas_measurement result;
    /* Stereo mean square relative to a full scale sine (mean square 0.5). */
    result.rms_dbfs = dbfs(2.0 * energy / frames / AVAS_CHANNELS);
    result.pitch_hz = NAN;
    for (size_t i = 0; i < AVAS_BANDS; ++i)
        result.band_dbfs[i] = -INFINITY;
    if (frames < 3 || energy == 0.0) {
        *out = result;
        return 0;
    }

    size_t length = 1;
    while (length < 2 * frames)
        length *= 2;
    fft_bin *bins = malloc(length * sizeof *bins);
    double *power = calloc(length / 2 + 1, sizeof *power);
    if (!bins || !power) {
        free(bins);
        free(power);
        return -1;
    }

    double window_energy = 0.0;
    for (size_t ch = 0; ch < AVAS_CHANNELS; ++ch) {
        mean[ch] /= frames;
        window_energy = 0.0;
        memset(bins, 0, length * sizeof *bins);
        for (size_t i = 0; i < frames; ++i) {
            double window = 0.5 * (1.0 - cos(tau * i / frames));
            double sample = samples[i * AVAS_CHANNELS + ch] / 32768.0;
            bins[i].real = window * (sample - mean[ch]);
            window_energy += window * window;
        }
        fft(bins, length);
        for (size_t i = 1; i <= length / 2; ++i) {
            double magnitude = bins[i].real * bins[i].real + bins[i].imaginary * bins[i].imaginary;
            power[i] += (i == length / 2 ? 1.0 : 2.0) * magnitude;
        }
    }
    free(bins);

    double step = (double)AVAS_RATE / length;
    double scale = 2.0 / (AVAS_CHANNELS * length * window_energy);
    /* Base ten third octave edges, with the 1 kHz center at index 17. */
    size_t bin = (size_t)ceil(1000.0 * pow(10.0, -1.75) / step);
    for (size_t band = 0; band < AVAS_BANDS; ++band) {
        double high = 1000.0 * pow(10.0, ((double)band - 16.5) / 10.0);
        double sum = 0.0;
        while (bin <= length / 2 && bin * step < high)
            sum += power[bin++];
        result.band_dbfs[band] = dbfs(scale * sum);
    }
    result.pitch_hz = estimate_pitch(power, length / 2, step);
    free(power);
    *out = result;
    return 0;
}

double avas_pitch_slope(double first_hz, double last_hz, double first_kmh, double last_kmh)
{
    if (!isfinite(first_hz) || !isfinite(last_hz) || first_hz <= 0.0 || last_hz <= 0.0 ||
        !isfinite(first_kmh) || !isfinite(last_kmh) || first_kmh == last_kmh)
        return NAN;
    double slope = (last_hz - first_hz) / first_hz / (last_kmh - first_kmh) * 100.0;
    return isfinite(slope) ? slope : NAN;
}
