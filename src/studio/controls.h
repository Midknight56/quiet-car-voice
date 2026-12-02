#ifndef STUDIO_CONTROLS_H
#define STUDIO_CONTROLS_H

#include <math.h>
#include <stdbool.h>
#include <string.h>
#include "dsp.h"

typedef struct {
    uint32_t id;
    avas_vehicle_signals vehicle;
} studio_drive;

static inline bool studio_number(const char **text, uint32_t limit, uint32_t *out)
{
    const char *p = *text;
    uint64_t number = 0;
    if (*p < '0' || *p > '9') return false;
    do {
        number = number * 10 + (unsigned)(*p++ - '0');
        if (number > limit) return false;
    } while (*p >= '0' && *p <= '9');
    *text = p;
    *out = (uint32_t)number;
    return true;
}

static inline bool studio_parse_drive(const char *text, studio_drive *out)
{
    if (strncmp(text, "drive ", 6)) return false;
    text += 6;
    uint32_t id, speed, gear, pedal, ready;
    if (!studio_number(&text, UINT32_MAX, &id) || !id || *text++ != ' ' ||
        !studio_number(&text, 60000, &speed) || *text++ != ' ' ||
        !studio_number(&text, AVAS_NEUTRAL, &gear) || *text++ != ' ' ||
        !studio_number(&text, 1000, &pedal) || *text++ != ' ' ||
        !studio_number(&text, 1, &ready) || *text)
        return false;
    *out = (studio_drive){ .id = id, .vehicle = {
        .speed_milli_kmh = speed, .pedal_permille = pedal, .gear = gear, .ready = ready
    } };
    return true;
}

static inline bool studio_near(const avas_measurement *expected, const avas_measurement *observed)
{
    if (expected->rms_dbfs == -INFINITY)
        return observed->rms_dbfs == -INFINITY;
    if (!isfinite(expected->rms_dbfs) || !isfinite(observed->rms_dbfs) ||
        fabs(expected->rms_dbfs - observed->rms_dbfs) > 1.5)
        return false;
    if (!isfinite(expected->pitch_hz))
        return !isfinite(observed->pitch_hz);
    return isfinite(observed->pitch_hz) &&
           fabs(expected->pitch_hz - observed->pitch_hz) <= fmax(2.0, expected->pitch_hz * 0.005);
}

static inline bool studio_matches_change(const avas_measurement *before,
                                         const avas_measurement *after,
                                         const avas_measurement *observed)
{
    return studio_near(after, observed) && !studio_near(before, observed);
}

#endif
