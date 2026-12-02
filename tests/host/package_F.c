#include "test.h"

#include "../../src/guard/watch.h"
#include <stdlib.h>

static int watch_blocks(void)
{
    avas_vehicle_signals moving = { .ready = 1, .gear = AVAS_DRIVE, .speed_milli_kmh = 5000 };
    avas_guard_watch watch = {0};
    const uint64_t start = UINT64_C(1000000000);
    CHECK(watch.state == AVAS_WAITING);
    avas_guard_begin(&watch, &moving, start);
    CHECK(watch.state == AVAS_TRACKING);
    avas_guard_block(&watch, avas_block_with_required(avas_block_value(0, 0, 1)), start + 10);
    CHECK(watch.state == AVAS_TRACKING);
    CHECK(watch.deadline > start + 10 + AVAS_GUARD_BLOCK_NS);
    CHECK(watch.deadline < start + 10 + 2 * AVAS_GUARD_BLOCK_NS);
    avas_guard_expire(&watch, watch.deadline - 1);
    CHECK(watch.state == AVAS_TRACKING);
    avas_guard_expire(&watch, watch.deadline);
    CHECK(watch.state == AVAS_BACKUP && watch.reason == AVAS_GUARD_TIMEOUT);
    avas_guard_block(&watch, avas_block_with_required(avas_block_value(1, 0, 1)), start + 2 * AVAS_GUARD_BLOCK_NS);
    CHECK(watch.state == AVAS_TRACKING);
    avas_guard_block(&watch, avas_block_with_required(avas_block_value(2, 0, 0)), start + 3 * AVAS_GUARD_BLOCK_NS);
    CHECK(watch.state == AVAS_BACKUP && watch.reason == AVAS_GUARD_SILENCE);
    avas_guard_block(&watch, avas_block_with_required(avas_block_value(3, 0, 1)), start + 4 * AVAS_GUARD_BLOCK_NS);
    CHECK(watch.state == AVAS_TRACKING);
    avas_guard_block(&watch, avas_block_with_required(avas_block_value(4, 1, 1)), start + 5 * AVAS_GUARD_BLOCK_NS);
    CHECK(watch.state == AVAS_TRACKING);
    avas_guard_block(&watch, avas_block_with_required(avas_block_value(5, 1, 0)), start + 6 * AVAS_GUARD_BLOCK_NS);
    CHECK(watch.state == AVAS_BACKUP && watch.reason == AVAS_GUARD_STALE);
    avas_guard_end(&watch);
    CHECK(watch.state == AVAS_WAITING && watch.deadline == 0);

    avas_guard_begin(&watch, &moving, start);
    avas_guard_disconnect(&watch);
    CHECK(watch.state == AVAS_BACKUP && watch.reason == AVAS_GUARD_DISCONNECT);
    avas_guard_begin(&watch, &moving, start + AVAS_GUARD_BLOCK_NS);
    CHECK(watch.state == AVAS_BACKUP);
    avas_guard_block(&watch, avas_block_with_required(avas_block_value(0, 0, 1)), start + 2 * AVAS_GUARD_BLOCK_NS);
    CHECK(watch.state == AVAS_TRACKING);

    avas_vehicle_signals parked = { .gear = AVAS_PARK };
    parked.old = 1;
    avas_guard_vehicle(&watch, &parked);
    avas_guard_block(&watch, avas_block_with_required(avas_block_value(1, 1, 0)), start + 3 * AVAS_GUARD_BLOCK_NS);
    CHECK(watch.state == AVAS_BACKUP && watch.reason == AVAS_GUARD_STALE);
    parked.old = 0;
    avas_guard_vehicle(&watch, &parked);
    avas_guard_block(&watch, avas_block_value(2, 0, 0), start + 4 * AVAS_GUARD_BLOCK_NS);
    CHECK(watch.state == AVAS_TRACKING);
    avas_guard_end(&watch);
    avas_guard_disconnect(&watch);
    CHECK(watch.state == AVAS_WAITING);

    /* Above the profile's top speed the engine is silent on purpose. No backup. */
    avas_vehicle_signals fast = { .ready = 1, .gear = AVAS_DRIVE, .speed_milli_kmh = 30000 };
    avas_guard_begin(&watch, &fast, start);
    avas_guard_block(&watch, avas_block_value(0, 0, 0), start + AVAS_GUARD_BLOCK_NS);
    CHECK(watch.state == AVAS_TRACKING);
    CHECK(!avas_block_required(avas_block_value(0, 0, 0)));
    CHECK(avas_block_required(avas_block_with_required(avas_block_value(0, 0, 0))));
    CHECK(avas_block_seq(avas_block_with_required(avas_block_value(7, 1, 1))) == 7);
    CHECK(avas_block_old(avas_block_with_required(avas_block_value(7, 1, 1))));
    CHECK(avas_block_audible(avas_block_with_required(avas_block_value(7, 1, 1))));
    avas_guard_end(&watch);

    /* The engine stops while the profile asks for no sound: no backup on timeout or disconnect. */
    avas_guard_begin(&watch, &fast, start);
    avas_guard_block(&watch, avas_block_value(0, 0, 0), start + AVAS_GUARD_BLOCK_NS);
    avas_guard_expire(&watch, watch.deadline);
    CHECK(watch.state == AVAS_TRACKING);
    avas_guard_disconnect(&watch);
    CHECK(watch.state != AVAS_BACKUP);
    avas_guard_end(&watch);
    /* It stops while sound is required: backup as before. */
    avas_guard_begin(&watch, &moving, start);
    avas_guard_block(&watch, avas_block_with_required(avas_block_value(0, 0, 1)), start + 10);
    avas_guard_disconnect(&watch);
    CHECK(watch.state == AVAS_BACKUP && watch.reason == AVAS_GUARD_DISCONNECT);
    avas_guard_end(&watch);
    return 0;
}

static int backup_bands(void)
{
    enum { blocks = 96 };
    int16_t samples[blocks * AVAS_BLOCK_SAMPLES];
    unsigned phase = 0;
    for (size_t i = 0; i < blocks; ++i)
        avas_guard_render(&phase, samples + i * AVAS_BLOCK_SAMPLES);
    for (size_t i = 0; i < blocks * AVAS_BLOCK_SAMPLES; i += AVAS_CHANNELS) {
        CHECK(samples[i] == samples[i + 1]);
        CHECK(abs(samples[i]) <= 8192);
        if (i >= 96 * AVAS_CHANNELS) CHECK(samples[i] == samples[i - 96 * AVAS_CHANNELS]);
    }
    avas_measurement signal;
    CHECK(avas_measure(samples, blocks * AVAS_FRAMES, &signal) == 0);
    CHECK(signal.band_dbfs[14] > -22.0); /* 500 Hz */
    CHECK(signal.band_dbfs[17] > -22.0); /* 1000 Hz */
    for (size_t i = 0; i < AVAS_BANDS; ++i)
        if (i != 14 && i != 17) CHECK(signal.band_dbfs[i] < -42.0);
    return 0;
}

int package_F(void)
{
    CHECK(watch_blocks() == 0);
    CHECK(backup_bands() == 0);
    return 0;
}
