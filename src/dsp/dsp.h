#ifndef AVAS_DSP_H
#define AVAS_DSP_H
#include <stddef.h>
#include <stdint.h>
#include "avas_msgs.h"

enum { AVAS_RATE = 48000, AVAS_FRAMES = 256, AVAS_CHANNELS = 2,
       AVAS_BLOCK_SAMPLES = AVAS_FRAMES * AVAS_CHANNELS,
       AVAS_MAX_LAYERS = 8, AVAS_BANDS = 31 };
typedef enum { AVAS_UN_01, AVAS_US_141 } avas_market;
typedef enum { AVAS_TONE, AVAS_NOISE } avas_layer_kind;
typedef struct {
    avas_layer_kind kind;
    double low_hz, high_hz, level_dbfs;
} avas_layer;
typedef struct {
    char name[64];
    avas_market market;
    size_t layer_count;
    avas_layer layers[AVAS_MAX_LAYERS];
    double pitch_pct_per_kmh, level_db_per_kmh, peak_limit_dbfs;
} avas_design;
typedef struct {
    avas_market market;
    double speed_min_exclusive_kmh, speed_max_kmh;
    double pitch_min_pct, pitch_from_kmh, pitch_to_kmh;
    double required_low_band_max_hz, forward_max_dba;
    int pause_prohibited;
} avas_profile;

/* Foundation. One signed 16 bit stereo block, interleaved left then right. */
void avas_silence(int16_t output[AVAS_BLOCK_SAMPLES]);

/* 4-A. Zero initialize once per stream. Phase is measured in cycles.
 * Render advances the state across calls. Rates and units follow DESIGN-FILE. */
typedef struct {
    double phase[AVAS_MAX_LAYERS], filter[AVAS_MAX_LAYERS][4];
    uint32_t noise_state;
} avas_render_state;
double avas_osc_sample(double *phase, double hz);
double avas_pitch_hz(double base_hz, double slope_pct, double speed_kmh);
double avas_level_dbfs(double base_dbfs, double slope_db, double speed_kmh);
void avas_render(const avas_design *design, const avas_vehicle_signals *vehicle,
                 avas_render_state *state, int16_t output[AVAS_BLOCK_SAMPLES]);

/* 4-B. Zero on success, nonzero on refusal. When capacity is nonzero,
 * write a terminated diagnostic on refusal. Commit output only on success.
 * Absent numeric profile values are NAN. An unknown boolean is -1. */
int avas_design_read(const char *path, avas_design *out, char *why, size_t capacity);
int avas_profile_read(const char *path, avas_profile *out, char *why, size_t capacity);
int avas_check(const avas_design *design, const avas_profile *profile,
               char *why, size_t capacity);

/* 4-C. One call measures one steady speed capture of interleaved stereo.
 * The caller owns all memory. Count is frames, not individual samples.
 * Bands in nominal third octave order, 20 Hz through 20 kHz inclusive.
 * Use minus infinity for silence. Pitch is NAN when no tone is present.
 * Return zero on success. Slope is percent of the first pitch per km/h. */
typedef struct {
    double band_dbfs[AVAS_BANDS], pitch_hz, rms_dbfs;
} avas_measurement;
int avas_measure(const int16_t *samples, size_t frames, avas_measurement *out);
double avas_pitch_slope(double first_hz, double last_hz, double first_kmh, double last_kmh);
#endif
