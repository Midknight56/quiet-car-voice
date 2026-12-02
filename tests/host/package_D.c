#include "test.h"
#include "../../src/vehicle/sample.h"
#include <string.h>

int package_D(void)
{
    const uint64_t stamp = UINT64_C(1234567890);
    avas_vehicle_signals stored = { .gear = AVAS_PARK, .old = 1 };
    avas_vehicle_signals input = {
        .updated_ns = UINT64_MAX, .speed_milli_kmh = 7250,
        .pedal_permille = 1000, .gear = AVAS_REVERSE, .ready = 1, .old = 1
    };
    memset(input.reserved, 0xff, sizeof input.reserved);
    CHECK(vehicle_accept(&stored, &input, stamp));
    CHECK(stored.updated_ns == stamp && stored.old == 0 && stored.ready == 1);
    CHECK(stored.speed_milli_kmh == 7250 && stored.pedal_permille == 1000);
    CHECK(stored.gear == AVAS_REVERSE);
    const uint8_t zero[sizeof input.reserved] = {0};
    CHECK(memcmp(stored.reserved, zero, sizeof zero) == 0);

    /* A sample expires at one second, including the exact boundary. */
    CHECK(vehicle_snapshot(&stored, stamp + 999999999).old == 0);
    CHECK(vehicle_snapshot(&stored, stamp + 1000000000).old == 1);
    CHECK(stored.old == 0);
    const avas_vehicle_signals accepted = stored;
    input.gear = AVAS_NEUTRAL + 1;
    CHECK(!vehicle_accept(&stored, &input, stamp + 1));
    input.gear = AVAS_DRIVE;
    input.ready = 2;
    CHECK(!vehicle_accept(&stored, &input, stamp + 1));
    input.ready = 0;
    input.pedal_permille = 1001;
    CHECK(!vehicle_accept(&stored, &input, stamp + 1));
    CHECK(memcmp(&accepted, &stored, sizeof stored) == 0);
    return 0;
}
