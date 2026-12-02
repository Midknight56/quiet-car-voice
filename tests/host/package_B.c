#define _POSIX_C_SOURCE 200809L
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "dsp.h"
#include "test.h"

static const char example[] =
    "version=0.1\n"
    "name=Soft glass\n"
    "market=un_r138_01\n"
    "layer=tone,220,220,-18\n"
    "layer=tone,880,880,-24\n"
    "layer=noise,1000,2000,-36\n"
    "pitch_pct_per_kmh=1.0\n"
    "level_db_per_kmh=0.1\n"
    "peak_limit_dbfs=-3\n";

static const char design_fields[] =
    "version=0.1\nname=Test\nmarket=un_r138_01\n"
    "pitch_pct_per_kmh=1\nlevel_db_per_kmh=0\npeak_limit_dbfs=-3\n";

static int read_design(const char *fields, const char *extra, avas_design *out,
                       char *why, size_t capacity)
{
    char path[] = "../../build/host/design-test-XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0)
        return -1;
    FILE *file = fdopen(fd, "w");
    int result = -1;
    if (file) {
        int written = fprintf(file, "%s%s", fields, extra);
        if (fclose(file) == 0 && written >= 0)
            result = avas_design_read(path, out, why, capacity);
    } else {
        close(fd);
    }
    unlink(path);
    return result;
}

static int read_profile(const char *input, avas_profile *out, char *why, size_t capacity)
{
    char path[] = "../../build/host/profile-test-XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0)
        return -1;
    FILE *file = fdopen(fd, "w");
    int result = -1;
    if (file) {
        int written = fputs(input, file);
        if (fclose(file) == 0 && written >= 0)
            result = avas_profile_read(path, out, why, capacity);
    } else {
        close(fd);
    }
    unlink(path);
    return result;
}

static int same_design(const avas_design *a, const avas_design *b)
{
    if (strcmp(a->name, b->name) || a->market != b->market ||
        a->layer_count != b->layer_count ||
        a->pitch_pct_per_kmh != b->pitch_pct_per_kmh ||
        a->level_db_per_kmh != b->level_db_per_kmh ||
        a->peak_limit_dbfs != b->peak_limit_dbfs)
        return 0;
    for (size_t i = 0; i < a->layer_count; ++i) {
        if (a->layers[i].kind != b->layers[i].kind ||
            a->layers[i].low_hz != b->layers[i].low_hz ||
            a->layers[i].high_hz != b->layers[i].high_hz ||
            a->layers[i].level_dbfs != b->layers[i].level_dbfs)
            return 0;
    }
    return 1;
}

int package_B(void)
{
    char why[160];
    avas_design design;
    avas_profile un, us, profile;
    const avas_design expected = {
        .name = "Soft glass", .market = AVAS_UN_01, .layer_count = 3,
        .layers = {{ AVAS_TONE, 220, 220, -18 }, { AVAS_TONE, 880, 880, -24 },
                   { AVAS_NOISE, 1000, 2000, -36 }},
        .pitch_pct_per_kmh = 1, .level_db_per_kmh = 0.1, .peak_limit_dbfs = -3
    };
    CHECK(read_design(example, "", &design, why, sizeof why) == 0);
    CHECK(same_design(&design, &expected));
    CHECK(avas_profile_read("../../profiles/un_r138_01.profile", &un, why, sizeof why) == 0);
    CHECK(un.speed_min_exclusive_kmh == 0 && un.speed_max_kmh == 20);
    CHECK(un.pause_prohibited == 1 && un.forward_max_dba == 75);
    CHECK(avas_check(&design, &un, why, sizeof why) == 0);

    const struct { const char *extra; const char *diagnostic; } bad_designs[] = {
        {"layer=tone,220,221,-18\n", "layer"},
        {"layer=noise,900,800,-18\n", "layer"},
        {"layer=tone,220,220,-18,4\n", "layer"},
        {"layer=tone,220,220,nan\n", "layer"},
        {"layer=tone,0x1p8,0x1p8,-18\n", "layer"},
        {"layer=tone,220,220,-18 Hz\n", "layer"},
        {"layer=tone,220,220,-18\nname=Duplicate\n", "duplicate"},
        {"layer=tone,220,220,-18\nother=1\n", "unknown"},
        {"", "layer"},
    };
    for (size_t i = 0; i < sizeof bad_designs / sizeof bad_designs[0]; ++i) {
        why[0] = '\0';
        CHECK(read_design(design_fields, bad_designs[i].extra, &design, why, sizeof why) > 0);
        CHECK(strstr(why, bad_designs[i].diagnostic));
        CHECK(same_design(&design, &expected));
    }
    CHECK(read_design("  name = Caf\303\251 \r\n # comment\r\n market=un_r138_01\r\n"
                      "layer= tone , +220 , 2.2e2 , -18\r\n\r\n"
                      "peak_limit_dbfs=-3\r\nlevel_db_per_kmh=0\r\n"
                      "pitch_pct_per_kmh=1\r\nversion=0.1", "",
                      &design, NULL, 0) == 0);
    CHECK(strcmp(design.name, "Caf\303\251") == 0 && design.layer_count == 1);
    CHECK(avas_check(&design, &un, why, sizeof why) > 0);
    CHECK(strstr(why, "band"));
    CHECK(read_design(design_fields, "layer=tone,220,220,-18\nlayer=tone,222,222,-24\n",
                      &design, why, sizeof why) == 0);
    CHECK(avas_check(&design, &un, why, sizeof why) > 0);
    CHECK(strstr(why, "band"));

    CHECK(avas_profile_read("../../profiles/us_fmvss_141.profile", &us, why, sizeof why) == 0);
    CHECK(us.speed_max_kmh == 30 && isnan(us.speed_min_exclusive_kmh));
    CHECK(isnan(us.pitch_min_pct) && isnan(us.pitch_from_kmh) && isnan(us.pitch_to_kmh));
    CHECK(isnan(us.required_low_band_max_hz) && isnan(us.forward_max_dba));
    CHECK(us.pause_prohibited == -1);
    CHECK(avas_check(&expected, &us, why, sizeof why) > 0);
    CHECK(strstr(why, "market"));

    design = expected;
    design.market = AVAS_US_141;
    design.pitch_pct_per_kmh = 0;
    CHECK(avas_check(&design, &us, why, sizeof why) == 0);
    CHECK(read_profile("version=0.1\nmarket=us_fmvss_141\nspeed_max_kmh=30\n"
                       "# HELPER ONLY: ignore claims in comments.\n"
                       "  # pitch_min_pct=90\n# pitch_from_kmh=5\n# pitch_to_kmh=20\n"
                       "# required_low_band_max_hz=100\n# pause_prohibited=true\n",
                       &profile, why, sizeof why) == 0);
    CHECK(isnan(profile.pitch_min_pct) && isnan(profile.required_low_band_max_hz));
    CHECK(profile.pause_prohibited == -1);
    CHECK(avas_check(&design, &profile, why, sizeof why) == 0);
    CHECK(read_profile("version=0.1\nmarket=us_fmvss_141\nspeed_max_kmh=30\n"
                       "pitch_min_pct=90\npitch_from_kmh=5\npitch_to_kmh=20\n",
                       &profile, why, sizeof why) == 0);
    CHECK(avas_check(&design, &profile, why, sizeof why) > 0);
    CHECK(strstr(why, "pitch"));
    CHECK(read_profile("version=0.1\nmarket=us_fmvss_141\nspeed_max_kmh=30\n"
                       "speed_min_exclusive_kmh=0\npause_prohibited=false\n"
                       "pitch_min_pct=0\n", &profile, why, sizeof why) == 0);
    CHECK(profile.speed_min_exclusive_kmh == 0 && profile.pause_prohibited == 0);
    CHECK(profile.pitch_min_pct == 0 && isnan(profile.pitch_from_kmh));
    CHECK(avas_check(&design, &profile, why, sizeof why) == 0);
    CHECK(read_profile("version=0.1\nmarket=un_r138_01\nspeed_max_kmh=20\n"
                       "speed_max_kmh=21\n", &profile, why, sizeof why) > 0);
    CHECK(strstr(why, "duplicate") && profile.market == AVAS_US_141);
    CHECK(read_profile("version=0.1\nmarket=un_r138_01\n", &profile, why, sizeof why) > 0);
    CHECK(strstr(why, "speed_max_kmh"));

    design = expected;
    design.pitch_pct_per_kmh = 20;
    CHECK(avas_check(&design, &un, why, sizeof why) == 0);
    design.market = AVAS_US_141;
    CHECK(avas_check(&design, &us, why, sizeof why) > 0);
    CHECK(strstr(why, "frequency"));
    design = expected;
    design.pitch_pct_per_kmh = 0.79;
    CHECK(avas_check(&design, &un, why, sizeof why) > 0);
    CHECK(strstr(why, "pitch"));
    design = expected;
    design.layers[0].low_hz = design.layers[0].high_hz = 22000;
    CHECK(avas_check(&design, &un, why, sizeof why) > 0);
    CHECK(strstr(why, "frequency"));
    design = expected;
    design.level_db_per_kmh = 2;
    CHECK(avas_check(&design, &un, why, sizeof why) > 0);
    CHECK(strstr(why, "level"));
    design = expected;
    design.layers[0].low_hz = design.layers[0].high_hz = 1800;
    design.layers[1].low_hz = design.layers[1].high_hz = 2200;
    design.layers[2].low_hz = 2500;
    design.layers[2].high_hz = 3500;
    CHECK(avas_check(&design, &un, why, sizeof why) > 0);
    CHECK(strstr(why, "1600"));
    return 0;
}
