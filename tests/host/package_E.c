#include <math.h>
#include <string.h>
#include "test.h"
#include "dsp.h"
#include "session.h"

int package_E(void)
{
    const avas_design design = {
        .layer_count = 1, .layers = {{ AVAS_TONE, 240, 240, -18 }},
        .pitch_pct_per_kmh = 1, .peak_limit_dbfs = -3
    };
    const avas_profile profile = {
        .speed_min_exclusive_kmh = 0, .speed_max_kmh = 20
    };
    avas_vehicle_signals sample = { .speed_milli_kmh = 20000, .gear = AVAS_DRIVE, .ready = 1 };
    avas_audio_session session = {0};
    int16_t pcm[AVAS_BLOCK_SAMPLES], expected[AVAS_BLOCK_SAMPLES];
    avas_render_state reference = {0};
    const int16_t zero[AVAS_BLOCK_SAMPLES] = {0};

    sample.old = 1;
    CHECK(!avas_session_block(&session, &design, &profile, &sample, pcm));
    CHECK(memcmp(pcm, zero, sizeof pcm) == 0);
    sample.old = 0;
    CHECK(avas_session_block(&session, &design, &profile, &sample, pcm));
    avas_render(&design, &sample, &reference, expected);
    CHECK(memcmp(pcm, expected, sizeof pcm) == 0);

    avas_vehicle_signals stale = { .speed_milli_kmh = 5000, .gear = AVAS_PARK, .old = 1 };
    CHECK(avas_session_block(&session, &design, &profile, &stale, pcm));
    avas_render(&design, &sample, &reference, expected);
    CHECK(memcmp(pcm, expected, sizeof pcm) == 0);

    /* Sound required follows the same band as rendering, also with no lower bound (US profile). */
    CHECK(avas_session_required(&session, &design, &profile));
    const avas_profile open_low = { .speed_min_exclusive_kmh = NAN, .speed_max_kmh = 30 };
    CHECK(avas_session_block(&session, &design, &open_low, &sample, pcm));
    CHECK(avas_session_required(&session, &design, &open_low));
    sample.speed_milli_kmh = 20001;
    CHECK(!avas_session_block(&session, &design, &profile, &sample, pcm));
    CHECK(!avas_session_required(&session, &design, &profile));
    CHECK(memcmp(pcm, zero, sizeof pcm) == 0);
    CHECK(!avas_session_block(&session, &design, &profile, &stale, pcm));
    sample.speed_milli_kmh = 0;
    CHECK(!avas_session_block(&session, &design, &profile, &sample, pcm));
    sample.speed_milli_kmh = 5000;
    sample.gear = AVAS_PARK;
    CHECK(!avas_session_block(&session, &design, &profile, &sample, pcm));
    sample.gear = AVAS_NEUTRAL;
    CHECK(!avas_session_block(&session, &design, &profile, &sample, pcm));
    sample.gear = AVAS_REVERSE;
    sample.ready = 0;
    CHECK(!avas_session_block(&session, &design, &profile, &sample, pcm));
    sample.ready = 1;
    CHECK(avas_session_block(&session, &design, &profile, &sample, pcm));
    const avas_profile us = { .speed_min_exclusive_kmh = NAN, .speed_max_kmh = 30 };
    sample.speed_milli_kmh = 30000;
    CHECK(avas_session_block(&session, &design, &us, &sample, pcm));
    sample.speed_milli_kmh = 30001;
    CHECK(!avas_session_block(&session, &design, &us, &sample, pcm));
    CHECK(!avas_session_block(&session, NULL, NULL, &sample, pcm));
    CHECK(memcmp(pcm, zero, sizeof pcm) == 0);

    CHECK(avas_block_deadline(100, 1) == 5333433);
    CHECK(avas_block_deadline(100, 3) == 16000100);
    CHECK(avas_block_deadline(100, 187500) == 1000000000100);
    CHECK(avas_block_lateness(99, 100) == 0);
    CHECK(avas_block_lateness(100, 100) == 0);
    CHECK(avas_block_lateness(101, 100) == 1);
    return 0;
}
