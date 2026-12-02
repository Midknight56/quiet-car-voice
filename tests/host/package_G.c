#include "test.h"

#include "../../src/studio/controls.h"

int package_G(void)
{
    studio_drive drive = {0};
    CHECK(studio_parse_drive("drive 42 12500 2 650 1", &drive));
    CHECK(drive.id == 42 && drive.vehicle.speed_milli_kmh == 12500);
    CHECK(drive.vehicle.gear == AVAS_REVERSE && drive.vehicle.pedal_permille == 650);
    CHECK(drive.vehicle.ready == 1 && drive.vehicle.updated_ns == 0);
    CHECK(!studio_parse_drive("drive 43 60001 1 0 1", &drive));
    CHECK(!studio_parse_drive("drive 43 20000 4 0 1", &drive));
    CHECK(!studio_parse_drive("drive 43 20000 1 1001 1", &drive));
    CHECK(!studio_parse_drive("drive 43 20000 1 0 2", &drive));
    CHECK(!studio_parse_drive("drive 43 20000 1 0 1 junk", &drive));
    CHECK(!studio_parse_drive("drive 43 +20000 1 0 1", &drive));
    CHECK(!studio_parse_drive("drive 4294967296 20000 1 0 1", &drive));
    CHECK(drive.id == 42 && drive.vehicle.speed_milli_kmh == 12500);

    avas_measurement quiet = { .pitch_hz = NAN, .rms_dbfs = -INFINITY };
    avas_measurement first = { .pitch_hz = 440, .rms_dbfs = -18 };
    avas_measurement next = { .pitch_hz = 506, .rms_dbfs = -16 };
    avas_measurement observed = { .pitch_hz = 505.5, .rms_dbfs = -16.2 };
    CHECK(studio_matches_change(&first, &next, &observed));
    CHECK(studio_matches_change(&quiet, &next, &observed));
    CHECK(studio_matches_change(&next, &quiet, &quiet));
    CHECK(!studio_matches_change(&first, &next, &first));
    CHECK(!studio_matches_change(&next, &next, &observed));
    CHECK(!studio_matches_change(&quiet, &next, &quiet));
    return 0;
}
