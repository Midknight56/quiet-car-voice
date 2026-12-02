#define _POSIX_C_SOURCE 200809L
#include <math.h>
#include "dsp.h"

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
