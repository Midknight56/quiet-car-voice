#ifndef AVAS_ENGINE_SESSION_H
#define AVAS_ENGINE_SESSION_H

#include <stdbool.h>
#include "dsp.h"

#define AVAS_SECOND_NS UINT64_C(1000000000)

typedef struct {
    avas_vehicle_signals last_fresh;
    avas_render_state render;
} avas_audio_session;

static inline uint64_t avas_block_deadline(uint64_t start, uint32_t blocks)
{
    return start + (uint64_t)blocks * AVAS_FRAMES * AVAS_SECOND_NS / AVAS_RATE;
}

static inline uint64_t avas_block_lateness(uint64_t completed, uint64_t deadline)
{
    return completed > deadline ? completed - deadline : 0;
}

/* True when the profile asks for sound for the last fresh vehicle state. */
static inline bool avas_session_required(const avas_audio_session *session, const avas_design *design,
                                         const avas_profile *profile)
{
    const avas_vehicle_signals *vehicle = &session->last_fresh;
    const double speed = vehicle->speed_milli_kmh / 1000.0;
    const bool moving_gear = vehicle->gear == AVAS_DRIVE || vehicle->gear == AVAS_REVERSE;
    /* The exact opposite of the silence test in avas_session_block, so a missing bound (NaN) behaves the same. */
    return design && vehicle->ready && moving_gear &&
           !(speed > profile->speed_max_kmh || speed <= profile->speed_min_exclusive_kmh);
}

static inline bool avas_session_block(avas_audio_session *session, const avas_design *design,
                                      const avas_profile *profile, const avas_vehicle_signals *sample,
                                      int16_t output[AVAS_BLOCK_SAMPLES])
{
    if (!sample->old)
        session->last_fresh = *sample;

    const avas_vehicle_signals *vehicle = &session->last_fresh;
    const double speed = vehicle->speed_milli_kmh / 1000.0;
    const bool moving_gear = vehicle->gear == AVAS_DRIVE || vehicle->gear == AVAS_REVERSE;
    if (!design || !vehicle->ready || !moving_gear ||
        speed > profile->speed_max_kmh || speed <= profile->speed_min_exclusive_kmh) {
        avas_silence(output);
        return false;
    }

    avas_render(design, vehicle, &session->render, output);
    for (size_t i = 0; i < AVAS_BLOCK_SAMPLES; ++i)
        if (output[i] != 0)
            return true;
    return false;
}

#endif
