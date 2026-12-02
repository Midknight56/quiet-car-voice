#include <math.h>
#include "session.h"
#include "test.h"

int package_I(void)
{
    const struct {
        const char *preset, *rules;
        avas_market market;
        uint32_t limit;
        bool standstill;
        double initial_hz;
    } markets[] = {
        {"../../presets/un.design", "../../profiles/un_r138_01.profile", AVAS_UN_01, 20000, false, 440},
        {"../../presets/us.design", "../../profiles/us_fmvss_141.profile", AVAS_US_141, 30000, true, 330}
    };
    for (size_t i = 0; i < sizeof markets / sizeof markets[0]; ++i) {
        avas_design design;
        avas_profile profile;
        char why[128];
        if (avas_design_read(markets[i].preset, &design, why, sizeof why) ||
            avas_profile_read(markets[i].rules, &profile, why, sizeof why) ||
            avas_check(&design, &profile, why, sizeof why)) {
            fprintf(stderr, "  %s\n", why);
            return 1;
        }
        CHECK(design.market == markets[i].market);
        CHECK(design.layers[0].low_hz == markets[i].initial_hz);
        CHECK(profile.speed_max_kmh == markets[i].limit / 1000.0);
        if (profile.market == AVAS_US_141) {
            CHECK(isnan(profile.speed_min_exclusive_kmh));
            CHECK(isnan(profile.pitch_min_pct));
            CHECK(isnan(profile.required_low_band_max_hz));
            CHECK(isnan(profile.forward_max_dba));
            CHECK(profile.pause_prohibited == -1);
        } else {
            CHECK(profile.speed_min_exclusive_kmh == 0);
        }
        const struct {
            uint32_t speed;
            uint8_t gear;
            bool sound;
        } cases[] = {
            {5000, AVAS_REVERSE, true},
            {0, AVAS_DRIVE, markets[i].standstill},
            {5000, AVAS_PARK, false},
            {markets[i].limit, AVAS_DRIVE, true},
            {markets[i].limit + 1, AVAS_DRIVE, false},
            {25000, AVAS_DRIVE, markets[i].market == AVAS_US_141}
        };
        avas_audio_session running = {0};
        for (size_t j = 0; j < sizeof cases / sizeof cases[0]; ++j) {
            avas_vehicle_signals signal = {
                .speed_milli_kmh = cases[j].speed, .gear = cases[j].gear, .ready = 1
            };
            int16_t block[AVAS_BLOCK_SAMPLES];
            CHECK(avas_session_block(&running, &design, &profile, &signal, block) == cases[j].sound);
            if (!cases[j].sound)
                CHECK(!avas_session_required(&running, &design, &profile));
        }
    }
    return 0;
}
