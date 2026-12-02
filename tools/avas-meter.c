#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "dsp.h"

enum { frame_bytes = AVAS_CHANNELS * 2 };

static int16_t decode_sample(const unsigned char *bytes)
{
    int value = bytes[0] + 256 * bytes[1];
    return (int16_t)(value < 32768 ? value : value - 65536);
}

static const char *measure_capture(const char *path, avas_measurement *result)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        return "cannot open capture";

    const char *error = "cannot read capture";
    int16_t *samples = NULL;
    if (fseek(file, 0, SEEK_END) != 0)
        goto done;
    long bytes = ftell(file);
    if (bytes < 0)
        goto done;
    if (bytes == 0 || bytes % frame_bytes != 0) {
        error = "expected complete stereo frames in a nonempty capture";
        goto done;
    }
    if ((uintmax_t)bytes > SIZE_MAX) {
        error = "capture is too large";
        goto done;
    }
    if (fseek(file, 0, SEEK_SET) != 0)
        goto done;

    size_t frames = (size_t)bytes / frame_bytes;
    samples = malloc(frames * AVAS_CHANNELS * sizeof *samples);
    if (!samples) {
        error = "cannot allocate capture memory";
        goto done;
    }
    unsigned char buffer[1024 * frame_bytes];
    for (size_t offset = 0; offset < frames;) {
        size_t count = frames - offset;
        if (count > sizeof buffer / frame_bytes)
            count = sizeof buffer / frame_bytes;
        if (fread(buffer, frame_bytes, count, file) != count)
            goto done;
        for (size_t i = 0; i < count * AVAS_CHANNELS; ++i)
            samples[offset * AVAS_CHANNELS + i] = decode_sample(&buffer[2 * i]);
        offset += count;
    }
    if (fgetc(file) != EOF || ferror(file))
        goto done;
    error = avas_measure(samples, frames, result) == 0 ? NULL : "cannot measure capture";

done:
    if (fclose(file) != 0 && !error)
        error = "cannot close capture";
    free(samples);
    return error;
}

static int read_speed(const char *text, double *value)
{
    char *end;
    errno = 0;
    *value = strtod(text, &end);
    return errno == 0 && end != text && !*end && isfinite(*value);
}

static void print_row(const char *name, double first, double last, int pair)
{
    printf("%s,%.9g", name, first);
    if (pair)
        printf(",%.9g", last);
    putchar('\n');
}

int main(int argc, char **argv)
{
    static const char *const centers[AVAS_BANDS] = {
        "20", "25", "31.5", "40", "50", "63", "80", "100", "125", "160", "200",
        "250", "315", "400", "500", "630", "800", "1000", "1250", "1600", "2000",
        "2500", "3150", "4000", "5000", "6300", "8000", "10000", "12500", "16000", "20000"
    };
    if (argc != 2 && argc != 5) {
        fputs("Usage: avas-meter capture.pcm [first_kmh last.pcm last_kmh]\n", stderr);
        return 2;
    }
    int pair = argc == 5;
    double first_kmh = NAN, last_kmh = NAN;
    if (pair && (!read_speed(argv[2], &first_kmh) || !read_speed(argv[4], &last_kmh) ||
                 !isfinite(last_kmh - first_kmh) || first_kmh == last_kmh)) {
        fputs("avas-meter: speed steps must be distinct finite numbers in km/h\n", stderr);
        return 2;
    }

    avas_measurement first, last = {0};
    const char *path = argv[1];
    const char *error = measure_capture(path, &first);
    if (!error && pair) {
        path = argv[3];
        error = measure_capture(path, &last);
    }
    if (error) {
        fprintf(stderr, "avas-meter: %s: %s\n", path, error);
        return 1;
    }

    puts(pair ? "metric,first,last" : "metric,first");
    if (pair)
        print_row("speed_kmh", first_kmh, last_kmh, pair);
    print_row("pitch_Hz", first.pitch_hz, last.pitch_hz, pair);
    print_row("rms_dBFS", first.rms_dbfs, last.rms_dbfs, pair);
    for (size_t i = 0; i < AVAS_BANDS; ++i) {
        char name[32];
        snprintf(name, sizeof name, "band_%s_Hz_dBFS", centers[i]);
        print_row(name, first.band_dbfs[i], last.band_dbfs[i], pair);
    }
    if (pair)
        printf("pitch_slope_pct_per_kmh,%.9g,\n",
               avas_pitch_slope(first.pitch_hz, last.pitch_hz, first_kmh, last_kmh));
    if (fflush(stdout) == EOF || ferror(stdout)) {
        fputs("avas-meter: cannot write meter sheet\n", stderr);
        return 1;
    }
    return 0;
}
