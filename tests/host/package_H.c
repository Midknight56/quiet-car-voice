#define _POSIX_C_SOURCE 200809L
#include <string.h>
#include <unistd.h>
#include "test.h"
#include "../../src/ai-designer/designer.c"

static int write_input(const char *path, const char *text)
{
    FILE *file = fopen(path, "w");
    if (!file) return 1;
    int result = fputs(text, file) == EOF;
    return fclose(file) == EOF || result;
}

static int same_file(const char *path, const char *expected)
{
    FILE *file = fopen(path, "r");
    if (!file) return 0;
    size_t length = strlen(expected);
    char buffer[512];
    int equal = length < sizeof buffer && fread(buffer, 1, sizeof buffer, file) == length &&
        !ferror(file) && memcmp(buffer, expected, length) == 0;
    return fclose(file) == 0 && equal;
}

static int check_proposals(const char *draft, const char *active)
{
    static const char body[] = "name = warm low hum\n"
        "tone1 = 220 Hz, level -5 dB\n"
        "tone2 = 880 Hz, level -10 dB\n"
        "noise_band = 1000 to 2000 Hz, level -20 dB\n";
    static const char expected[] = "# proposal_source=host\nversion=0.1\n"
        "name=warm low hum\nmarket=un_r138_01\n"
        "layer=tone,220,220,-5\nlayer=tone,880,880,-10\nlayer=noise,1000,2000,-20\n"
        "pitch_pct_per_kmh=1.5\nlevel_db_per_kmh=0.1\npeak_limit_dbfs=-3\n";
    const char *profile = "../../profiles/un_r138_01.profile";
    char text[256], why[256];
    avas_design checked;
    CHECK(write_input(active, "previous design\n") == 0);
    snprintf(text, sizeof text, "%spitch_per_kmh = 0.1 %%\n", body);
    CHECK(write_input(draft, text) == 0);
    CHECK(avas_designer_apply("host", draft, profile, active, why, sizeof why) != 0);
    CHECK(strstr(why, "pitch rise") != NULL);
    CHECK(same_file(active, "previous design\n"));

    snprintf(text, sizeof text, "%spitch_per_kmh = 1.5 %%\n", body);
    CHECK(write_input(draft, text) == 0);
    CHECK(avas_designer_apply("host", draft, profile, active, why, sizeof why) == 0);
    CHECK(same_file(active, expected));
    CHECK(avas_design_read(active, &checked, why, sizeof why) == 0);
    CHECK(checked.layers[2].high_hz == 2000 && checked.pitch_pct_per_kmh == 1.5);
    const avas_vehicle_signals vehicle = { .speed_milli_kmh = 5000, .gear = AVAS_DRIVE, .ready = 1 };
    avas_render_state render = {0};
    int16_t samples[AVAS_BLOCK_SAMPLES];
    avas_render(&checked, &vehicle, &render, samples);
    size_t audible = 0;
    for (size_t i = 0; i < AVAS_BLOCK_SAMPLES; ++i) audible += samples[i] != 0;
    CHECK(audible > 0);
    CHECK(avas_designer_apply("unknown", draft, profile, active, why, sizeof why) != 0);
    CHECK(same_file(active, expected));

    snprintf(text, sizeof text, "%spitch_per_kmh = 1.5 %%\nextra text\n", body);
    CHECK(write_input(draft, text) == 0);
    CHECK(avas_designer_apply("guest", draft, profile, active, why, sizeof why) != 0);
    CHECK(same_file(active, expected));

    snprintf(text, sizeof text, "%spitch_per_kmh = 1.5 %% [end of text]\n\n\n", body);
    CHECK(write_input(draft, text) == 0);
    CHECK(avas_designer_apply("guest", draft, profile, active, why, sizeof why) == 0);
    snprintf(text, sizeof text, "# proposal_source=guest%s", strchr(expected, '\n'));
    CHECK(same_file(active, text));

    CHECK(write_input(draft, "name = warm low hum\r\n"
        "tone1 = 220 Hz, level -5 dB\r\n"
        "tone2 = 880 Hz, level -10 dB\r\n"
        "noise_band = 1000 to 2000 Hz, level -20 dB\r\n"
        "pitch_per_kmh = 1.5 %\r\n") == 0);
    CHECK(avas_designer_apply("host", draft, profile, active, why, sizeof why) == 0);
    CHECK(same_file(active, expected));
    puts("4-H checked and rendered a proposal and preserved the active file on refusal");
    return 0;
}

int package_H(void)
{
    char dir[] = "../../build/host/t8.XXXXXX";
    CHECK(mkdtemp(dir) != NULL);
    char draft[sizeof dir + 8], active[sizeof dir + 8];
    snprintf(draft, sizeof draft, "%s/draft", dir);
    snprintf(active, sizeof active, "%s/active", dir);
    int result = check_proposals(draft, active);
    unlink(draft);
    unlink(active);
    if (rmdir(dir) != 0) return 1;
    return result;
}
