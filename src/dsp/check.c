#include <math.h>
#include "design_internal.h"

const char *avas_invalid_profile(const avas_profile *profile)
{
    if (profile->market != AVAS_UN_01 && profile->market != AVAS_US_141)
        return "unknown profile market";
    if (!isfinite(profile->speed_max_kmh) || profile->speed_max_kmh < 0)
        return "speed_max_kmh must be finite and at least zero";
    double lower = profile->speed_min_exclusive_kmh;
    if (!isnan(lower) && (!isfinite(lower) || lower < 0 || lower >= profile->speed_max_kmh))
        return "speed_min_exclusive_kmh must be at least zero and below speed_max_kmh";
    const double nonnegative[] = {
        profile->pitch_min_pct, profile->pitch_from_kmh, profile->pitch_to_kmh,
        profile->required_low_band_max_hz
    };
    const char *const diagnostics[] = {
        "pitch_min_pct must be finite and at least zero",
        "pitch_from_kmh must be finite and at least zero",
        "pitch_to_kmh must be finite and at least zero",
        "required_low_band_max_hz must be finite and at least zero"
    };
    for (size_t i = 0; i < sizeof nonnegative / sizeof nonnegative[0]; ++i) {
        if (!isnan(nonnegative[i]) && (!isfinite(nonnegative[i]) || nonnegative[i] < 0))
            return diagnostics[i];
    }
    if (profile->pitch_from_kmh >= profile->pitch_to_kmh)
        return "pitch_from_kmh must be below pitch_to_kmh";
    if (isinf(profile->forward_max_dba))
        return "forward_max_dba must be finite";
    if (profile->pause_prohibited < -1 || profile->pause_prohibited > 1)
        return "pause_prohibited must be true, false or unknown";
    return NULL;
}

static double pitch_multiplier(const avas_design *design, double speed)
{
    return 1.0 + design->pitch_pct_per_kmh * (speed - 5.0) / 100.0;
}

static int check_range(const avas_design *design, const avas_profile *profile,
                       char *why, size_t capacity)
{
    double speeds[] = {
        isnan(profile->speed_min_exclusive_kmh) ? 0.0 : profile->speed_min_exclusive_kmh,
        profile->speed_max_kmh
    };
    for (size_t i = 0; i < sizeof speeds / sizeof speeds[0]; ++i) {
        double speed = speeds[i];
        double multiplier = pitch_multiplier(design, speed);
        double lowest = INFINITY;
        int open_edge = i == 0 && !isnan(profile->speed_min_exclusive_kmh);
        for (size_t j = 0; j < design->layer_count; ++j) {
            const avas_layer *layer = &design->layers[j];
            double low = layer->low_hz * multiplier;
            double high = layer->high_hz * multiplier;
            /* Equality at the open edge is safe if the other edge is strictly inside. */
            if (!(low >= 0 && high <= AVAS_RATE / 2.0) ||
                (!open_edge && (low == 0 || high == AVAS_RATE / 2.0)))
                return avas_rule_error(why, capacity,
                                       "layer %zu frequency is out of range at %g km/h", j + 1, speed);
            double level = layer->level_dbfs + design->level_db_per_kmh * (speed - 5.0);
            if (!isfinite(level) || level > 0)
                return avas_rule_error(why, capacity,
                                       "layer %zu level is out of range at %g km/h", j + 1, speed);
            lowest = fmin(lowest, low);
        }
        if (!isnan(profile->required_low_band_max_hz) &&
            lowest > profile->required_low_band_max_hz)
            return avas_rule_error(why, capacity, "no band at or below %g Hz at %g km/h",
                                   profile->required_low_band_max_hz, speed);
    }
    return 0;
}

static int spans_two_bands(const avas_design *design)
{
    unsigned occupied = 0;
    /* The 1 kHz band has index 17 in the nominal 20 Hz to 20 kHz series. */
    double lower = 1000.0 * pow(10.0, (-17.0 - 0.5) / 10.0);
    for (int band = 0; band < AVAS_BANDS; ++band) {
        double upper = 1000.0 * pow(10.0, (band - 17.0 + 0.5) / 10.0);
        for (size_t i = 0; i < design->layer_count; ++i) {
            const avas_layer *layer = &design->layers[i];
            int overlaps = layer->kind == AVAS_TONE
                ? layer->low_hz >= lower && layer->low_hz < upper
                : layer->high_hz > lower && layer->low_hz < upper;
            if (overlaps) {
                if (++occupied == 2)
                    return 1;
                break;
            }
        }
        lower = upper;
    }
    return 0;
}

int avas_check(const avas_design *design, const avas_profile *profile,
               char *why, size_t capacity)
{
    if (!design || !profile)
        return avas_rule_error(why, capacity, "check needs a design and a profile");
    const char *problem = avas_invalid_profile(profile);
    if (problem)
        return avas_rule_error(why, capacity, "%s", problem);
    if (design->market != profile->market)
        return avas_rule_error(why, capacity, "design market does not match profile market");
    if (!design->layer_count || design->layer_count > AVAS_MAX_LAYERS)
        return avas_rule_error(why, capacity, "expected one to eight layers");
    for (size_t i = 0; i < design->layer_count; ++i) {
        if (!avas_valid_layer(&design->layers[i]))
            return avas_rule_error(why, capacity, "layer %zu has invalid fields", i + 1);
    }
    if (!isfinite(design->pitch_pct_per_kmh) || !isfinite(design->level_db_per_kmh))
        return avas_rule_error(why, capacity, "pitch and level slopes must be finite");
    if (!isfinite(design->peak_limit_dbfs) || design->peak_limit_dbfs > 0)
        return avas_rule_error(why, capacity, "peak_limit_dbfs must be finite and at most 0");
    int result = check_range(design, profile, why, capacity);
    if (result)
        return result;
    if (!spans_two_bands(design))
        return avas_rule_error(why, capacity, "project check needs two distinct bands at 5 km/h");

    if (!isnan(profile->pitch_min_pct) && !isnan(profile->pitch_from_kmh) &&
        !isnan(profile->pitch_to_kmh)) {
        double first = pitch_multiplier(design, profile->pitch_from_kmh);
        double last = pitch_multiplier(design, profile->pitch_to_kmh);
        double slope = design->pitch_pct_per_kmh / first;
        if (!(first > 0 && isfinite(first) && last > 0 && isfinite(last) && isfinite(slope)) ||
            slope < profile->pitch_min_pct)
            return avas_rule_error(why, capacity, "pitch rise must be at least %g percent per km/h",
                                   profile->pitch_min_pct);
    }
    return 0;
}
