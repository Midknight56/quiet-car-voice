#include <math.h>
#include <string.h>
#include "dsp.h"
#include "test.h"

static const double tau = 6.2831853071795864769;

static int measure_tone(const avas_design *design, avas_vehicle_signals vehicle,
                        avas_render_state *state, double *hz, double *dbfs)
{
    enum { blocks = 75, frames = blocks * AVAS_FRAMES };
    int16_t samples[AVAS_BLOCK_SAMPLES];
    double energy = 0.0, first = 0.0, last = 0.0;
    int previous = 0, crossings = 0;

    for (int block = 0; block < blocks; ++block) {
        avas_render(design, &vehicle, state, samples);
        for (int i = 0; i < AVAS_FRAMES; ++i) {
            int n = block * AVAS_FRAMES + i;
            int sample = samples[AVAS_CHANNELS * i];
            CHECK(sample == samples[AVAS_CHANNELS * i + 1]);
            double unit = sample / 32768.0;
            energy += unit * unit;
            if (n && previous <= 0 && sample > 0) {
                last = n - 1 - (double)previous / (sample - previous);
                if (crossings++ == 0)
                    first = last;
            }
            previous = sample;
        }
    }
    CHECK(crossings > 1);
    *hz = (crossings - 1) * AVAS_RATE / (last - first);
    *dbfs = 10.0 * log10(2.0 * energy / frames);
    return 0;
}

static int tone_laws(void)
{
    avas_design design = {
        .layer_count = 1, .layers = {{AVAS_TONE, 400, 400, -20}},
        .pitch_pct_per_kmh = 1.0, .level_db_per_kmh = 0.2,
        .peak_limit_dbfs = -3
    };
    avas_vehicle_signals vehicle = {
        .speed_milli_kmh = 5000, .gear = AVAS_DRIVE, .ready = 1
    };
    avas_render_state state = {0};
    double hz, dbfs;

    CHECK(avas_pitch_hz(400.0, 1.0, 0.0) == 380.0);
    CHECK(avas_level_dbfs(-20.0, 0.2, 0.0) == -21.0);
    CHECK(measure_tone(&design, vehicle, &state, &hz, &dbfs) == 0);
    CHECK(fabs(hz - 400.0) < 0.1);
    CHECK(fabs(dbfs + 20.0) < 0.01);
    vehicle.speed_milli_kmh = 20000;
    vehicle.gear = AVAS_REVERSE;
    CHECK(measure_tone(&design, vehicle, &state, &hz, &dbfs) == 0);
    CHECK(fabs(hz - 460.0) < 0.1);
    CHECK(fabs(dbfs + 17.0) < 0.01);

    int16_t first[AVAS_BLOCK_SAMPLES], second[AVAS_BLOCK_SAMPLES];
    memset(&state, 0, sizeof state);
    vehicle.speed_milli_kmh = 5000;
    avas_render(&design, &vehicle, &state, first);
    vehicle.speed_milli_kmh = 20000;
    avas_render(&design, &vehicle, &state, second);
    CHECK(first[0] == 0);
    for (int i = 0; i < AVAS_FRAMES; ++i) {
        double phase = (400.0 * AVAS_FRAMES + 460.0 * i) / AVAS_RATE;
        double expected = 32768.0 * pow(10.0, -17.0 / 20.0) * sin(tau * phase);
        CHECK(fabs(second[AVAS_CHANNELS * i] - expected) <= 1.0);
    }
    return 0;
}

enum { probes = 4 };
static void noise_power(const avas_design *design, unsigned speed_milli_kmh,
                        double power[probes])
{
    const int bins[probes] = {2, 10, 16, 30};
    avas_vehicle_signals vehicle = {
        .speed_milli_kmh = speed_milli_kmh, .gear = AVAS_DRIVE, .ready = 1
    };
    avas_render_state state = {0};
    int16_t samples[AVAS_BLOCK_SAMPLES];

    for (int block = 0; block < 64; ++block) {
        avas_render(design, &vehicle, &state, samples);
        for (int bin = 0; bin < probes; ++bin) {
            double real = 0.0, imaginary = 0.0;
            for (int i = 0; i < AVAS_FRAMES; ++i) {
                double angle = tau * bins[bin] * i / AVAS_FRAMES;
                int sample = samples[AVAS_CHANNELS * i];
                real += sample * cos(angle);
                imaginary += sample * sin(angle);
            }
            power[bin] += real * real + imaginary * imaginary;
        }
    }
}

static int noise_laws(void)
{
    avas_design design = {
        .layer_count = 1, .layers = {{AVAS_NOISE, 1800, 2000, -12}},
        .pitch_pct_per_kmh = 4.0, .level_db_per_kmh = 0.2,
        .peak_limit_dbfs = 0
    };
    double slow[probes] = {0}, fast[probes] = {0}, quiet[probes] = {0};
    noise_power(&design, 5000, slow);
    noise_power(&design, 20000, fast);
    CHECK(slow[1] > 8.0 * fmax(fmax(slow[0], slow[2]), slow[3]));
    CHECK(fast[2] > 8.0 * fmax(fmax(fast[0], fast[1]), fast[3]));
    design.level_db_per_kmh = 0;
    noise_power(&design, 20000, quiet);
    CHECK(fabs(10.0 * log10(fast[2] / quiet[2]) - 3.0) < 0.02);

    avas_vehicle_signals vehicle = {
        .speed_milli_kmh = 5000, .gear = AVAS_DRIVE, .ready = 1
    };
    avas_render_state state = {0}, fresh = {0};
    int16_t first[AVAS_BLOCK_SAMPLES], next[AVAS_BLOCK_SAMPLES];
    int16_t repeat[AVAS_BLOCK_SAMPLES];
    avas_render(&design, &vehicle, &state, first);
    avas_render(&design, &vehicle, &state, next);
    avas_render(&design, &vehicle, &fresh, repeat);
    CHECK(memcmp(first, next, sizeof first) != 0);
    CHECK(memcmp(first, repeat, sizeof first) == 0);
    return 0;
}

static int peak_ceiling(void)
{
    avas_design design = {
        .layer_count = 3,
        .layers = {{AVAS_TONE, 400, 400, 0}, {AVAS_TONE, 400, 400, 0},
                   {AVAS_NOISE, 900, 1200, -20}},
        .peak_limit_dbfs = -6
    };
    avas_vehicle_signals vehicle = {
        .speed_milli_kmh = 5000, .gear = AVAS_DRIVE, .ready = 1
    };
    avas_render_state state = {0};
    int16_t samples[AVAS_BLOCK_SAMPLES];
    int maximum = 0, minimum = 0;
    double limit = 32768.0 * pow(10.0, -6.0 / 20.0);

    avas_render(&design, &vehicle, &state, samples);
    for (int i = 0; i < AVAS_BLOCK_SAMPLES; i += AVAS_CHANNELS) {
        int sample = samples[i];
        CHECK(sample == samples[i + 1]);
        CHECK(fabs((double)sample) <= limit);
        if (sample > maximum)
            maximum = sample;
        if (sample < minimum)
            minimum = sample;
    }
    CHECK(maximum >= limit - 1.0);
    CHECK(minimum <= -limit + 1.0);
    return 0;
}

int package_A(void)
{
    CHECK(tone_laws() == 0);
    CHECK(noise_laws() == 0);
    CHECK(peak_ceiling() == 0);
    return 0;
}
