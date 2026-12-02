#ifndef AVAS_GUARD_HOST_TEST
#define _POSIX_C_SOURCE 200809L
#endif
#include <math.h>
#include <stdio.h>
#include "dsp.h"

#ifndef AVAS_GUARD_HOST_TEST
/* The guard build compiles this directory without a math library. Use the
 * compiler's number tests and leave the unused design check out of the build. */
#undef isfinite
#undef isinf
#undef isnan
#define isfinite __builtin_isfinite
#define isinf __builtin_isinf
#define isnan __builtin_isnan
static int unused_design_check(const avas_design *, const avas_profile *, char *, size_t)
    __attribute__((unused));
#define avas_check unused_design_check

#include "../dsp/design.c"
#include "../dsp/check.c"
#endif

int avas_guard_profile_read(const char *design_path, const char *profile_dir,
                            avas_profile *out, char *why, size_t capacity)
{
    avas_design design;
    if (avas_design_read(design_path, &design, why, capacity) != 0) return -1;
    const char *name = design.market == AVAS_UN_01 ? "un_r138_01.profile" : "us_fmvss_141.profile";
    char path[4096];
    int length = snprintf(path, sizeof path, "%s/%s", profile_dir, name);
    if (length < 0 || (size_t)length >= sizeof path) {
        snprintf(why, capacity, "profile path is too long");
        return -1;
    }

    avas_profile profile;
    if (avas_profile_read(path, &profile, why, capacity) != 0) return -1;
    if (profile.market != design.market) {
        snprintf(why, capacity, "profile market does not match the design");
        return -1;
    }
    *out = profile;
    return 0;
}
