#ifndef AVAS_GUARD_WATCH_H
#define AVAS_GUARD_WATCH_H

#include "dsp.h"

#define AVAS_GUARD_BLOCK_NS (AVAS_FRAMES * UINT64_C(1000000000) / AVAS_RATE)
/* Allow a block to arrive late and leave time to write the first backup block. */
#define AVAS_GUARD_TIMEOUT_NS (AVAS_GUARD_BLOCK_NS + AVAS_GUARD_BLOCK_NS / 3)

enum avas_guard_reason {
    AVAS_GUARD_TIMEOUT, AVAS_GUARD_DISCONNECT, AVAS_GUARD_SILENCE, AVAS_GUARD_STALE
};

typedef struct {
    enum avas_guard_state state;
    enum avas_guard_reason reason;
    uint64_t deadline;
    int moving;
    /* Sound required in the last engine block. Until the first block, the vehicle state stands in. */
    int required;
} avas_guard_watch;

static inline int avas_guard_moving(const avas_vehicle_signals *vehicle)
{
    return vehicle->ready && vehicle->speed_milli_kmh &&
           (vehicle->gear == AVAS_DRIVE || vehicle->gear == AVAS_REVERSE);
}

static inline void avas_guard_vehicle(avas_guard_watch *watch, const avas_vehicle_signals *vehicle)
{
    if (!vehicle->old) watch->moving = avas_guard_moving(vehicle);
}

static inline void avas_guard_begin(avas_guard_watch *watch, const avas_vehicle_signals *vehicle,
                                   uint64_t now)
{
    if (watch->state == AVAS_WAITING) {
        watch->state = AVAS_TRACKING;
        /* The first snapshot still contains the last accepted input when old. */
        watch->moving = avas_guard_moving(vehicle);
        watch->required = watch->moving;
    }
    avas_guard_vehicle(watch, vehicle);
    watch->deadline = now + AVAS_GUARD_TIMEOUT_NS;
}

static inline void avas_guard_backup(avas_guard_watch *watch, enum avas_guard_reason reason)
{
    if (watch->state != AVAS_BACKUP) watch->reason = reason;
    watch->state = AVAS_BACKUP;
    watch->deadline = 0;
}

static inline void avas_guard_expire(avas_guard_watch *watch, uint64_t now)
{
    if (watch->state != AVAS_TRACKING || now < watch->deadline) return;
    /* A missing block matters only where the profile asks for sound. The guard has no fresh speed once the
     * engine stops, so it goes by the last block: if the car then slows into the band, it stays quiet. */
    if (watch->required) avas_guard_backup(watch, AVAS_GUARD_TIMEOUT);
    else watch->deadline = now + AVAS_GUARD_TIMEOUT_NS;
}

static inline void avas_guard_block(avas_guard_watch *watch, uint32_t value, uint64_t now)
{
    watch->required = avas_block_required(value);
    /* Only the engine knows the profile's speed band. It marks blocks where sound is required. */
    if (avas_block_required(value) && !avas_block_audible(value)) {
        avas_guard_backup(watch, avas_block_old(value) ? AVAS_GUARD_STALE : AVAS_GUARD_SILENCE);
        return;
    }
    watch->state = AVAS_TRACKING;
    watch->deadline = now + AVAS_GUARD_TIMEOUT_NS;
}

static inline void avas_guard_disconnect(avas_guard_watch *watch)
{
    if (watch->state == AVAS_WAITING) return;
    if (watch->required || watch->state == AVAS_BACKUP) avas_guard_backup(watch, AVAS_GUARD_DISCONNECT);
    else watch->state = AVAS_WAITING;
}

static inline void avas_guard_end(avas_guard_watch *watch)
{
    *watch = (avas_guard_watch){0};
}

static inline int avas_guard_sine(unsigned phase)
{
    /* A quarter wave at 4096 peak. The full wave is 96 frames. */
    static const int16_t quarter[] = {
        0, 268, 535, 799, 1060, 1317, 1567, 1812, 2048, 2276, 2493, 2701, 2896,
        3080, 3250, 3406, 3547, 3674, 3784, 3879, 3956, 4017, 4061, 4087, 4096
    };
    unsigned mirror = phase % 48;
    int sample = quarter[mirror <= 24 ? mirror : 48 - mirror];
    return phase < 48 ? sample : -sample;
}

static inline void avas_guard_render(unsigned *phase, int16_t block[AVAS_BLOCK_SAMPLES])
{
    _Static_assert(AVAS_RATE == 48000 && AVAS_CHANNELS == 2, "backup tone format");
    for (size_t i = 0; i < AVAS_FRAMES; ++i) {
        /* One and two cycles per 96 frames give 500 and 1000 Hz. */
        int16_t sample = avas_guard_sine(*phase) + avas_guard_sine(2 * *phase % 96);
        block[2 * i] = sample;
        block[2 * i + 1] = sample;
        *phase = (*phase + 1) % 96;
    }
}

#endif
