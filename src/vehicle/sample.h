#ifndef AVAS_VEHICLE_SAMPLE_H
#define AVAS_VEHICLE_SAMPLE_H

#include <stdbool.h>
#include "avas_msgs.h"

#define VEHICLE_EXPIRY_NS UINT64_C(1000000000)

static inline bool vehicle_accept(avas_vehicle_signals *stored,
                                  const avas_vehicle_signals *input, uint64_t now)
{
    if (input->gear > AVAS_NEUTRAL || input->ready > 1 || input->pedal_permille > 1000)
        return false;
    *stored = (avas_vehicle_signals){
        .updated_ns = now,
        .speed_milli_kmh = input->speed_milli_kmh,
        .pedal_permille = input->pedal_permille,
        .gear = input->gear,
        .ready = input->ready
    };
    return true;
}

static inline avas_vehicle_signals vehicle_snapshot(const avas_vehicle_signals *stored,
                                                     uint64_t now)
{
    avas_vehicle_signals reply = *stored;
    reply.old = now - reply.updated_ns >= VEHICLE_EXPIRY_NS;
    return reply;
}

#endif
