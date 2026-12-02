#define _POSIX_C_SOURCE 200809L
#include <locale.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "design_internal.h"

enum { VERSION, MARKET, FIRST_FIELD };
enum { NAME = FIRST_FIELD, LAYER, PITCH, LEVEL, PEAK };
enum { PROFILE_MAX = FIRST_FIELD, PROFILE_PAUSE };

static const char *const design_keys[] = {
    "version", "market", "name", "layer", "pitch_pct_per_kmh",
    "level_db_per_kmh", "peak_limit_dbfs", NULL
};

static const char *const profile_keys[] = {
    "version", "market", "speed_max_kmh", "pause_prohibited",
    "speed_min_exclusive_kmh", "pitch_min_pct", "pitch_from_kmh", "pitch_to_kmh",
    "required_low_band_max_hz", "forward_max_dba", NULL
};

int avas_rule_error(char *why, size_t capacity, const char *format, ...)
{
    if (capacity && why) {
        va_list args;
        va_start(args, format);
        vsnprintf(why, capacity, format, args);
        va_end(args);
    }
    return 1;
}

static int space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static char *trim(char *text)
{
    while (space(*text))
        ++text;
    char *end = text + strlen(text);
    while (end > text && space(end[-1]))
        --end;
    *end = '\0';
    return text;
}

static int digit(char c)
{
    return c >= '0' && c <= '9';
}

static int number(const char *text, double *out)
{
    const char *p = text;
    if (*p == '+' || *p == '-')
        ++p;
    const char *integer = p;
    while (digit(*p))
        ++p;
    int has_digits = p != integer;
    const char *dot = NULL;
    if (*p == '.') {
        dot = p;
        const char *fraction = ++p;
        while (digit(*p))
            ++p;
        has_digits |= p != fraction;
    }
    if (!has_digits)
        return 0;
    if (*p == 'e' || *p == 'E') {
        ++p;
        if (*p == '+' || *p == '-')
            ++p;
        const char *exponent = p;
        while (digit(*p))
            ++p;
        if (p == exponent)
            return 0;
    }
    if (*p)
        return 0;

    /* Keep the file syntax fixed without changing the caller's locale. */
    char *localized = NULL;
    if (dot) {
        const char *decimal = localeconv()->decimal_point;
        if (strcmp(decimal, ".")) {
            size_t prefix = (size_t)(dot - text);
            size_t digits = strlen(decimal);
            size_t suffix = strlen(dot + 1) + 1;
            localized = malloc(prefix + digits + suffix);
            if (!localized)
                return 0;
            memcpy(localized, text, prefix);
            memcpy(localized + prefix, decimal, digits);
            memcpy(localized + prefix + digits, dot + 1, suffix);
            text = localized;
        }
    }
    char *tail;
    double value = strtod(text, &tail);
    int valid = tail != text && !*tail && isfinite(value);
    free(localized);
    if (!valid)
        return 0;
    *out = value;
    return 1;
}

static int valid_name(const char *text, size_t length)
{
    if (!length || length >= sizeof ((avas_design *)0)->name)
        return 0;
    const unsigned char *p = (const unsigned char *)text;
    const unsigned char *end = p + length;
    while (p < end) {
        unsigned value = *p++;
        if (value < 0x80) {
            if (value < 0x20 || value == 0x7f)
                return 0;
            continue;
        }
        unsigned count, minimum;
        if (value >= 0xc2 && value <= 0xdf) {
            count = 1;
            minimum = 0xa0;
            value &= 0x1f;
        } else if (value >= 0xe0 && value <= 0xef) {
            count = 2;
            minimum = 0x800;
            value &= 0x0f;
        } else if (value >= 0xf0 && value <= 0xf4) {
            count = 3;
            minimum = 0x10000;
            value &= 0x07;
        } else {
            return 0;
        }
        if ((size_t)(end - p) < count)
            return 0;
        while (count--) {
            if ((*p & 0xc0) != 0x80)
                return 0;
            value = (value << 6) | (*p++ & 0x3f);
        }
        if (value < minimum || (value >= 0xd800 && value <= 0xdfff) || value > 0x10ffff)
            return 0;
    }
    return 1;
}

int avas_valid_layer(const avas_layer *layer)
{
    return isfinite(layer->low_hz) && isfinite(layer->high_hz) &&
           isfinite(layer->level_dbfs) && layer->low_hz > 0 &&
           layer->high_hz < AVAS_RATE / 2.0 && layer->level_dbfs <= 0 &&
           ((layer->kind == AVAS_TONE && layer->low_hz == layer->high_hz) ||
            (layer->kind == AVAS_NOISE && layer->low_hz < layer->high_hz));
}

static int layer_value(char *text, avas_layer *layer)
{
    char *parts[4];
    for (size_t i = 0; i < 3; ++i) {
        char *comma = strchr(text, ',');
        if (!comma)
            return 0;
        *comma = '\0';
        parts[i] = trim(text);
        text = comma + 1;
    }
    parts[3] = trim(text);
    if (!strcmp(parts[0], "tone"))
        layer->kind = AVAS_TONE;
    else if (!strcmp(parts[0], "noise"))
        layer->kind = AVAS_NOISE;
    else
        return 0;
    return number(parts[1], &layer->low_hz) && number(parts[2], &layer->high_hz) &&
           number(parts[3], &layer->level_dbfs) && avas_valid_layer(layer);
}

static const char *design_field(void *out, unsigned key, char *value)
{
    avas_design *design = out;
    switch (key) {
    case NAME:
        if (!valid_name(value, strlen(value)))
            return "expected 1 to 63 UTF8 bytes without control characters";
        strcpy(design->name, value);
        return NULL;
    case LAYER:
        if (design->layer_count >= AVAS_MAX_LAYERS)
            return "expected at most eight layers";
        if (!layer_value(value, &design->layers[design->layer_count]))
            return "expected tone or noise, two valid frequency edges and a level at most 0 dBFS";
        ++design->layer_count;
        return NULL;
    case PITCH:
        return number(value, &design->pitch_pct_per_kmh) ? NULL : "expected a finite decimal";
    case LEVEL:
        return number(value, &design->level_db_per_kmh) ? NULL : "expected a finite decimal";
    case PEAK:
        return number(value, &design->peak_limit_dbfs) && design->peak_limit_dbfs <= 0
            ? NULL : "expected a finite decimal at most 0 dBFS";
    }
    return "unknown field";
}

static const char *profile_field(void *out, unsigned key, char *value)
{
    avas_profile *profile = out;
    if (key == PROFILE_PAUSE) {
        if (!strcmp(value, "true"))
            profile->pause_prohibited = 1;
        else if (!strcmp(value, "false"))
            profile->pause_prohibited = 0;
        else
            return "expected true or false";
        return NULL;
    }
    double *const fields[] = {
        &profile->speed_max_kmh, NULL, &profile->speed_min_exclusive_kmh,
        &profile->pitch_min_pct, &profile->pitch_from_kmh, &profile->pitch_to_kmh,
        &profile->required_low_band_max_hz, &profile->forward_max_dba
    };
    return number(value, fields[key - PROFILE_MAX]) ? NULL : "expected a finite decimal";
}

static const char *field_value(avas_market *market, unsigned key, char *value,
                               const char *(*parse)(void *, unsigned, char *), void *out)
{
    if (key == VERSION)
        return !strcmp(value, "0.1") ? NULL : "expected version 0.1";
    if (key != MARKET)
        return parse(out, key, value);
    if (!strcmp(value, "un_r138_01"))
        *market = AVAS_UN_01;
    else if (!strcmp(value, "us_fmvss_141"))
        *market = AVAS_US_141;
    else
        return "unknown market";
    return NULL;
}

static int read_fields(FILE *file, const char *const keys[], unsigned required,
                       int repeatable, avas_market *market,
                       const char *(*parse)(void *, unsigned, char *), void *out,
                       char *why, size_t capacity)
{
    char *line = NULL;
    size_t size = 0, line_number = 0;
    unsigned seen = 0;
    int result = 0;
    ssize_t length;
    while ((length = getline(&line, &size, file)) >= 0) {
        ++line_number;
        if (memchr(line, '\0', (size_t)length)) {
            result = avas_rule_error(why, capacity, "line %zu: embedded NUL", line_number);
            break;
        }
        char *text = trim(line);
        if (!*text || *text == '#')
            continue;
        char *equals = strchr(text, '=');
        if (!equals) {
            result = avas_rule_error(why, capacity, "line %zu: expected key=value", line_number);
            break;
        }
        *equals = '\0';
        char *name = trim(text);
        unsigned key = 0;
        while (keys[key] && strcmp(name, keys[key]))
            ++key;
        const char *problem;
        if (!keys[key])
            problem = "unknown field";
        else if ((int)key != repeatable && (seen & (1u << key)))
            problem = "duplicate field";
        else
            problem = field_value(market, key, trim(equals + 1), parse, out);
        if (problem) {
            result = avas_rule_error(why, capacity, "line %zu: %s: %s", line_number, name, problem);
            break;
        }
        seen |= 1u << key;
    }
    if (!result && (!feof(file) || ferror(file)))
        result = avas_rule_error(why, capacity, "cannot read file near line %zu", line_number + 1);
    if (!result) {
        for (unsigned key = 0; key < required; ++key) {
            if (!(seen & (1u << key))) {
                result = avas_rule_error(why, capacity, "missing field: %s", keys[key]);
                break;
            }
        }
    }
    free(line);
    return result;
}

static int read_file(const char *path, const char *const keys[], unsigned required,
                     int repeatable, avas_market *market,
                     const char *(*parse)(void *, unsigned, char *), void *out,
                     char *why, size_t capacity)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        return avas_rule_error(why, capacity, "cannot open file: %s", path);
    int result = read_fields(file, keys, required, repeatable, market, parse, out, why, capacity);
    if (fclose(file) && !result)
        result = avas_rule_error(why, capacity, "cannot close file: %s", path);
    return result;
}

int avas_design_read(const char *path, avas_design *out, char *why, size_t capacity)
{
    if (!path || !out)
        return avas_rule_error(why, capacity, "design reader needs a path and output");
    avas_design design = {0};
    int result = read_file(path, design_keys, PEAK + 1, LAYER, &design.market,
                           design_field, &design, why, capacity);
    if (!result)
        *out = design;
    return result;
}

int avas_profile_read(const char *path, avas_profile *out, char *why, size_t capacity)
{
    if (!path || !out)
        return avas_rule_error(why, capacity, "profile reader needs a path and output");
    avas_profile profile = {
        .speed_min_exclusive_kmh = NAN, .speed_max_kmh = NAN, .pitch_min_pct = NAN,
        .pitch_from_kmh = NAN, .pitch_to_kmh = NAN, .required_low_band_max_hz = NAN,
        .forward_max_dba = NAN, .pause_prohibited = -1
    };
    int result = read_file(path, profile_keys, PROFILE_MAX + 1, -1, &profile.market,
                           profile_field, &profile, why, capacity);
    if (result)
        return result;
    const char *problem = avas_invalid_profile(&profile);
    if (problem)
        return avas_rule_error(why, capacity, "%s", problem);
    *out = profile;
    return 0;
}
