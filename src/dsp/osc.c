#include <math.h>
#include "dsp.h"

static const double pi = 3.14159265358979323846;
static const double full_scale = 32768.0;

typedef struct {
    double a1, a2, a3, damping;
} bandpass;

typedef struct {
    double hz, gain;
    bandpass band;
} layer_settings;

double avas_osc_sample(double *phase, double hz)
{
    double sample = sin(2.0 * pi * *phase);
    double next = *phase + hz / AVAS_RATE;
    *phase = next - floor(next);
    return sample;
}

static double white_noise(uint32_t *state)
{
    uint32_t next = *state;
    if (!next)
        next = UINT32_C(0x6d2b79f5);
    next ^= next << 13;
    next ^= next >> 17;
    next ^= next << 5;
    *state = next;
    return next / 2147483648.0 - 1.0;
}

static bandpass noise_band(double low_hz, double high_hz)
{
    /* Warp the edges so each is half power after conversion to digital. */
    double low = tan(pi * (low_hz / AVAS_RATE));
    double high = tan(pi * (high_hz / AVAS_RATE));
    double g = sqrt(low) * sqrt(high);
    double width = high - low;
    double a1 = 1.0 / (1.0 + g * g + width);
    double a2 = g * a1;
    return (bandpass){a1, a2, g * a2, g > 0.0 ? width / g : 0.0};
}

static double noise_sample(const bandpass *band, double history[4], uint32_t *state)
{
    /* The two integrator values carry across blocks as the edges move. */
    double input = white_noise(state) - history[1];
    double middle = band->a1 * history[0] + band->a2 * input;
    double low = history[1] + band->a2 * history[0] + band->a3 * input;
    history[0] = 2.0 * middle - history[0];
    history[1] = 2.0 * low - history[1];
    return band->damping * middle;
}

void avas_render(const avas_design *design, const avas_vehicle_signals *vehicle,
                 avas_render_state *state, int16_t output[AVAS_BLOCK_SAMPLES])
{
    layer_settings settings[AVAS_MAX_LAYERS];
    double speed = vehicle->speed_milli_kmh / 1000.0;
    double ceiling = floor(full_scale * pow(10.0, design->peak_limit_dbfs / 20.0));
    double upper = fmin(ceiling, INT16_MAX);
    double lower = fmax(-ceiling, INT16_MIN);

    for (size_t i = 0; i < design->layer_count; ++i) {
        const avas_layer *layer = &design->layers[i];
        double low = avas_pitch_hz(layer->low_hz, design->pitch_pct_per_kmh, speed);
        double level = avas_level_dbfs(layer->level_dbfs, design->level_db_per_kmh, speed);
        settings[i].hz = low;
        settings[i].gain = pow(10.0, level / 20.0);
        if (layer->kind == AVAS_NOISE) {
            double high = avas_pitch_hz(layer->high_hz, design->pitch_pct_per_kmh, speed);
            settings[i].band = noise_band(low, high);
        }
    }

    for (size_t frame = 0; frame < AVAS_FRAMES; ++frame) {
        double mix = 0.0;
        for (size_t i = 0; i < design->layer_count; ++i) {
            double sample;
            if (design->layers[i].kind == AVAS_NOISE)
                sample = noise_sample(&settings[i].band, state->filter[i], &state->noise_state);
            else
                sample = avas_osc_sample(&state->phase[i], settings[i].hz);
            mix += sample * settings[i].gain;
        }
        int16_t sample = (int16_t)lround(fmax(lower, fmin(upper, mix * full_scale)));
        output[frame * AVAS_CHANNELS] = sample;
        output[frame * AVAS_CHANNELS + 1] = sample;
    }
}
