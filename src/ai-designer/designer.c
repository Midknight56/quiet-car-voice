#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "designer.h"
#include "dsp.h"

typedef char draft_number[10];

struct draft {
    char name[64];
    draft_number first, first_level, second, second_level;
    draft_number low, high, noise_level, pitch;
};

static int refuse(char *why, size_t capacity, const char *reason)
{
    if (why && capacity) snprintf(why, capacity, "%s", reason);
    return -1;
}

static int file_error(char *why, size_t capacity, const char *operation, int error)
{
    if (why && capacity) snprintf(why, capacity, "%s: %s", operation, strerror(error));
    return -1;
}

static int take(const char **input, const char *literal)
{
    size_t length = strlen(literal);
    if (strncmp(*input, literal, length) != 0) return 0;
    *input += length;
    return 1;
}

static int is_letter(char value)
{
    return (value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z');
}

static int read_name(const char **input, char name[64])
{
    const char *start = *input;
    unsigned words = 0;
    do {
        if (++words > 5 || !is_letter(**input)) return 0;
        do ++*input; while (is_letter(**input));
    } while (take(input, " "));
    size_t length = (size_t)(*input - start);
    if (length >= 64) return 0;
    memcpy(name, start, length);
    name[length] = '\0';
    return take(input, "\n");
}

static int is_digit(char value)
{
    return value >= '0' && value <= '9';
}

static int read_number(const char **input, draft_number number, int signed_value)
{
    const char *start = *input;
    if (signed_value) take(input, "-");
    const char *whole = *input;
    while (is_digit(**input)) ++*input;
    if (*input == whole || *input - whole > 5) return 0;
    if (take(input, ".")) {
        const char *fraction = *input;
        while (is_digit(**input)) ++*input;
        if (*input == fraction || *input - fraction > 2) return 0;
    }
    size_t length = (size_t)(*input - start);
    memcpy(number, start, length);
    number[length] = '\0';
    return 1;
}

static int read_tone(const char **input, const char *key, draft_number hz, draft_number level)
{
    return take(input, key) && read_number(input, hz, 0) && take(input, " Hz, level ") &&
           read_number(input, level, 1) && take(input, " dB\n");
}

static int parse_draft(const char *input, struct draft *draft)
{
    if (!(take(&input, "name = ") && read_name(&input, draft->name) &&
          read_tone(&input, "tone1 = ", draft->first, draft->first_level) &&
          read_tone(&input, "tone2 = ", draft->second, draft->second_level) &&
          take(&input, "noise_band = ") && read_number(&input, draft->low, 0) &&
          take(&input, " to ") && read_number(&input, draft->high, 0) &&
          take(&input, " Hz, level ") && read_number(&input, draft->noise_level, 1) &&
          take(&input, " dB\npitch_per_kmh = ") && read_number(&input, draft->pitch, 0) &&
          take(&input, " %"))) return 0;
    take(&input, "\n");
    return *input == '\0';
}

static int read_draft(const char *path, struct draft *draft, char *why, size_t capacity)
{
    FILE *file = fopen(path, "rb");
    if (!file) return file_error(why, capacity, "open draft", errno);
    char text[512];
    size_t used = fread(text, 1, sizeof text, file);
    int read_error = ferror(file) ? errno : 0;
    if (fclose(file) == EOF && !read_error) read_error = errno;
    if (read_error) return file_error(why, capacity, "read draft", read_error);
    if (used == sizeof text || memchr(text, '\0', used))
        return refuse(why, capacity, "invalid draft text");
    size_t length = 0;
    for (size_t i = 0; i < used; ++i) {
        if (text[i] == '\r' && i + 1 < used && text[i + 1] == '\n') continue;
        text[length++] = text[i];
    }
    used = length;
    static const char footer[] = " [end of text]\n\n\n";
    const size_t tail = sizeof footer - 1;
    if (used >= tail && memcmp(text + used - tail, footer, tail) == 0) used -= tail;
    text[used] = '\0';
    if (!parse_draft(text, draft))
        return refuse(why, capacity, "expected the five line design draft");
    return 0;
}

static int write_design(FILE *file, const struct draft *draft, const char *source, avas_market market)
{
    return fprintf(file, "# proposal_source=%s\nversion=0.1\nname=%s\nmarket=%s\n"
                         "layer=tone,%s,%s,%s\nlayer=tone,%s,%s,%s\nlayer=noise,%s,%s,%s\n"
                         "pitch_pct_per_kmh=%s\nlevel_db_per_kmh=0.1\npeak_limit_dbfs=-3\n",
                   source, draft->name, market == AVAS_UN_01 ? "un_r138_01" : "us_fmvss_141",
                   draft->first, draft->first, draft->first_level,
                   draft->second, draft->second, draft->second_level,
                   draft->low, draft->high, draft->noise_level, draft->pitch);
}

int avas_designer_apply(const char *source, const char *draft_path, const char *profile_path,
                        const char *active_path, char *why, size_t capacity)
{
    if (why && capacity) *why = '\0';
    if (!source || (strcmp(source, "host") && strcmp(source, "guest")))
        return refuse(why, capacity, "proposal source must be host or guest");
    if (!draft_path || !profile_path || !active_path || !*active_path)
        return refuse(why, capacity, "expected draft, profile and active paths");
    struct draft draft;
    avas_profile profile;
    if (read_draft(draft_path, &draft, why, capacity) ||
        avas_profile_read(profile_path, &profile, why, capacity)) return -1;

    static const char suffix[] = ".tmp.XXXXXX";
    size_t length = strlen(active_path);
    char *pending = malloc(length + sizeof suffix);
    if (!pending) return file_error(why, capacity, "allocate proposal path", errno);
    memcpy(pending, active_path, length);
    memcpy(pending + length, suffix, sizeof suffix);
    int fd = mkstemp(pending);
    if (fd < 0) {
        int error = errno;
        free(pending);
        return file_error(why, capacity, "create staged proposal", error);
    }
    FILE *file = fdopen(fd, "w");
    int error = 0;
    if (!file) {
        error = errno;
        close(fd);
    } else {
        if (write_design(file, &draft, source, profile.market) < 0) error = errno;
        if (fclose(file) == EOF && !error) error = errno;
    }

    avas_design checked;
    int result = error ? file_error(why, capacity, "write staged proposal", error) :
        avas_design_read(pending, &checked, why, capacity);
    if (!result) result = avas_check(&checked, &profile, why, capacity);
    if (!result && rename(pending, active_path) != 0)
        result = file_error(why, capacity, "activate checked proposal", errno);
    if (result) unlink(pending);
    free(pending);
    return result;
}
