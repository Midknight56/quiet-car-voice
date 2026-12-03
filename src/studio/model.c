#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "model.h"

enum { preview_blocks = 24, sample_frames = 4096, frame_bytes = AVAS_CHANNELS * 2 };
static const uint64_t second = UINT64_C(1000000000);
static const char *const studio_presets[2] = { "glass.design", "city.design" };
static const char *const profile_paths[] = { "un_r138_01.profile", "us_fmvss_141.profile" };
static const char *const market_labels[] = { "UN R138, 01 series", "US FMVSS 141" };
static const char *const centers[AVAS_BANDS] = {
    "20", "25", "31.5", "40", "50", "63", "80", "100", "125", "160", "200",
    "250", "315", "400", "500", "630", "800", "1000", "1250", "1600", "2000",
    "2500", "3150", "4000", "5000", "6300", "8000", "10000", "12500", "16000", "20000"
};
static struct {
    const char *approved, *engine, *guard;
    avas_design design;
    avas_profile profile;
    avas_vehicle_signals vehicle;
    avas_measurement preview, actual, previous;
    bool preview_valid, actual_valid, have_vehicle;
    struct stat capture, guard_capture;
    uint64_t began_ns, seen_ns, guard_ns, held_stamp;
    uint32_t id;
    const char *delay;
} studio;

static uint64_t now_ns(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) return 0;
    return (uint64_t)ts.tv_sec * second + ts.tv_nsec;
}

static bool same_controls(const avas_vehicle_signals *a, const avas_vehicle_signals *b)
{
    return a->speed_milli_kmh == b->speed_milli_kmh && a->gear == b->gear &&
           a->pedal_permille == b->pedal_permille && a->ready == b->ready;
}

static bool read_vehicle(avas_vehicle_signals *vehicle)
{
    int fd = open(AVAS_VEHICLE_PATH, O_RDONLY);
    if (fd < 0) return false;
    ssize_t bytes;
    do bytes = read(fd, vehicle, sizeof *vehicle); while (bytes < 0 && errno == EINTR);
    close(fd);
    return bytes == sizeof *vehicle;
}

static bool write_vehicle(const avas_vehicle_signals *vehicle)
{
    int fd = open(AVAS_VEHICLE_PATH, O_WRONLY);
    if (fd < 0) return false;
    ssize_t bytes;
    do bytes = write(fd, vehicle, sizeof *vehicle); while (bytes < 0 && errno == EINTR);
    close(fd);
    return bytes == sizeof *vehicle;
}

static bool read_capture_stats(const char *path, struct stat *stats)
{
    return stat(path, stats) == 0 && S_ISREG(stats->st_mode);
}

static bool same_file(const struct stat *a, const struct stat *b)
{
    return a->st_dev == b->st_dev && a->st_ino == b->st_ino;
}

static bool measure_capture(const char *path, const struct stat *snapshot, avas_measurement *out)
{
    off_t end = snapshot->st_size - snapshot->st_size % (AVAS_FRAMES * frame_bytes);
    unsigned char bytes[sample_frames * frame_bytes];
    if (end < (off_t)sizeof bytes) return false;

    int fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) return false;
    struct stat opened;
    bool valid = !fstat(fd, &opened) && same_file(snapshot, &opened) &&
                 pread(fd, bytes, sizeof bytes, end - (off_t)sizeof bytes) == sizeof bytes;
    close(fd);
    if (!valid) return false;

    int16_t samples[sample_frames * AVAS_CHANNELS];
    for (size_t i = 0; i < sample_frames * AVAS_CHANNELS; ++i) {
        int value = bytes[2 * i] + 256 * bytes[2 * i + 1];
        samples[i] = (int16_t)(value < 32768 ? value : value - 65536);
    }
    return avas_measure(samples, sample_frames, out) == 0;
}

static void measure_preview(void)
{
    int16_t samples[preview_blocks * AVAS_BLOCK_SAMPLES];
    avas_render_state state = {0};
    double speed = studio.vehicle.speed_milli_kmh / 1000.0;
    bool active = studio.vehicle.ready && (studio.vehicle.gear == AVAS_DRIVE ||
                  studio.vehicle.gear == AVAS_REVERSE) && speed <= studio.profile.speed_max_kmh &&
                  !(speed <= studio.profile.speed_min_exclusive_kmh);
    for (size_t i = 0; i < preview_blocks; ++i) {
        int16_t *block = samples + i * AVAS_BLOCK_SAMPLES;
        if (active) avas_render(&studio.design, &studio.vehicle, &state, block);
        else avas_silence(block);
    }
    const size_t offset = preview_blocks * AVAS_FRAMES - sample_frames;
    studio.preview_valid = avas_measure(samples + offset * AVAS_CHANNELS,
                                        sample_frames, &studio.preview) == 0;
}

static bool load_checked(const char *path, avas_design *design, avas_profile *profile,
                         char *why, size_t capacity)
{
    return avas_design_read(path, design, why, capacity) == 0 &&
           avas_profile_read(profile_paths[design->market], profile, why, capacity) == 0 &&
           avas_check(design, profile, why, capacity) == 0;
}

bool studio_approve(const char *body, size_t size, char *why, size_t capacity)
{
    if (!size || size > STUDIO_DESIGN_LIMIT || memchr(body, 0, size)) {
        snprintf(why, capacity, "Expected a nonempty design text file");
        return false;
    }
    char temp[4096];
    int length = snprintf(temp, sizeof temp, "%s.XXXXXX", studio.approved);
    if (length < 0 || (size_t)length >= sizeof temp) {
        snprintf(why, capacity, "Approved file path is too long");
        return false;
    }
    int fd = mkstemp(temp);
    if (fd < 0) {
        snprintf(why, capacity, "Could not create the approved file");
        return false;
    }
    FILE *file = fdopen(fd, "wb");
    bool stored = false;
    if (file) {
        stored = fwrite(body, 1, size, file) == size;
        if (fclose(file)) stored = false;
    } else close(fd);

    avas_design design;
    avas_profile profile;
    bool valid = stored && load_checked(temp, &design, &profile, why, capacity);
    if (!stored || (valid && (chmod(temp, 0644) || rename(temp, studio.approved)))) {
        snprintf(why, capacity, "Could not save the approved file");
        valid = false;
    }
    if (!valid) {
        unlink(temp);
        return false;
    }
    studio.design = design;
    studio.profile = profile;
    studio.actual_valid = false;
    studio.began_ns = studio.seen_ns = 0;
    studio.delay = "idle";
    measure_preview();
    return true;
}

const char *studio_init(const char *approved, const char *engine, const char *guard)
{
    static char why[256];
    studio.approved = approved;
    studio.engine = engine;
    studio.guard = guard;
    studio.delay = "idle";
    (void)read_capture_stats(guard, &studio.guard_capture);
    studio.have_vehicle = read_vehicle(&studio.vehicle);
    FILE *file = fopen(approved, "rb");
    if (file) {
        fclose(file);
        if (!load_checked(approved, &studio.design, &studio.profile, why, sizeof why)) return why;
        measure_preview();
        return NULL;
    }
    if (errno != ENOENT) return "Could not open the approved file";
    file = fopen(studio_presets[0], "rb");
    if (!file) return "Could not open the default preset";
    char body[STUDIO_DESIGN_LIMIT + 1];
    size_t size = fread(body, 1, sizeof body, file);
    bool error = ferror(file);
    fclose(file);
    if (error) return "Could not read the default preset";
    return studio_approve(body, size, why, sizeof why) ? NULL : why;
}

bool studio_drive_update(const studio_drive *drive, char *why, size_t capacity)
{
    avas_vehicle_signals prior = {0}, accepted;
    bool have_prior = read_vehicle(&prior);
    bool changed = !have_prior || !same_controls(&prior, &drive->vehicle);
    struct stat capture;
    avas_measurement previous;
    bool have_capture = changed && read_capture_stats(studio.engine, &capture) &&
                        measure_capture(studio.engine, &capture, &previous);
    if (!write_vehicle(&drive->vehicle) || !read_vehicle(&accepted) ||
        !same_controls(&accepted, &drive->vehicle) || accepted.old ||
        (have_prior && accepted.updated_ns <= prior.updated_ns)) {
        snprintf(why, capacity, "Vehicle update could not be confirmed");
        return false;
    }
    if (!studio.have_vehicle || !same_controls(&accepted, &studio.vehicle)) {
        studio.vehicle = accepted;
        measure_preview();
    }
    studio.vehicle = accepted;
    studio.have_vehicle = true;
    studio.id = drive->id;
    studio.held_stamp = accepted.updated_ns;
    studio.began_ns = accepted.updated_ns;
    studio.seen_ns = 0;
    studio.actual_valid = false;
    studio.delay = changed ? "unavailable" : "unchanged";
    if (have_capture && studio.preview_valid) {
        studio.capture = capture;
        studio.previous = previous;
        studio.delay = studio_near(&studio.preview, &previous) ? "unchanged" : "pending";
    }
    return true;
}

bool studio_hold(uint32_t id)
{
    avas_vehicle_signals current;
    if (id != studio.id || !read_vehicle(&current) || current.old ||
        current.updated_ns != studio.held_stamp || !same_controls(&current, &studio.vehicle))
        return false;
    avas_vehicle_signals sample = { .speed_milli_kmh = current.speed_milli_kmh,
        .pedal_permille = current.pedal_permille, .gear = current.gear, .ready = current.ready };
    if (!write_vehicle(&sample) || !read_vehicle(&current) || current.old ||
        !same_controls(&current, &sample))
        return false;
    studio.vehicle = current;
    studio.held_stamp = current.updated_ns;
    return true;
}

static void observe(void)
{
    uint64_t now = now_ns();
    avas_vehicle_signals vehicle;
    studio.have_vehicle = read_vehicle(&vehicle);
    if (!studio.have_vehicle || vehicle.old || vehicle.updated_ns != studio.held_stamp ||
        !same_controls(&studio.vehicle, &vehicle)) {
        studio.actual_valid = false;
        if (!strcmp(studio.delay, "pending")) studio.delay = "unavailable";
    }
    if (studio.have_vehicle && !same_controls(&studio.vehicle, &vehicle)) {
        studio.vehicle = vehicle;
        measure_preview();
    }
    if (studio.have_vehicle) studio.vehicle = vehicle;

    struct stat stats;
    if (read_capture_stats(studio.guard, &stats)) {
        if ((!same_file(&studio.guard_capture, &stats) || stats.st_size > studio.guard_capture.st_size) &&
            stats.st_size >= AVAS_FRAMES * frame_bytes)
            studio.guard_ns = now;
        studio.guard_capture = stats;
    } else studio.guard_ns = 0;
    if (studio.guard_ns && now - studio.guard_ns >= second) studio.guard_ns = 0;

    if (strcmp(studio.delay, "pending")) return;
    if (!now || now < studio.began_ns || now - studio.began_ns >= 2 * second) {
        studio.delay = "unavailable";
        return;
    }
    if (!read_capture_stats(studio.engine, &stats) || !same_file(&studio.capture, &stats) ||
        stats.st_size < studio.capture.st_size) {
        studio.delay = "unavailable";
        return;
    }
    if (stats.st_size - studio.capture.st_size < (sample_frames + AVAS_FRAMES) * frame_bytes)
        return;
    avas_measurement observed;
    if (measure_capture(studio.engine, &stats, &observed) &&
        studio_matches_change(&studio.previous, &studio.preview, &observed)) {
        studio.actual = observed;
        studio.actual_valid = true;
        studio.seen_ns = now;
        studio.delay = "measured";
    }
}

static void output_format(studio_output *out, const char *format, ...)
{
    if (out->overflow) return;
    va_list args;
    va_start(args, format);
    size_t remaining = sizeof out->data - out->used;
    int written = vsnprintf(out->data + out->used, remaining, format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= remaining) {
        out->overflow = true;
        return;
    }
    out->used += (size_t)written;
}

static void output_char(studio_output *out, int value)
{
    output_format(out, "%c", value);
}

static void output_text(studio_output *out, const char *text)
{
    output_format(out, "%s", text);
}

static void studio_json_string(studio_output *out, const char *value)
{
    output_char(out, '"');
    for (const unsigned char *p = (const unsigned char *)value; *p; ++p) {
        if (*p == '"' || *p == '\\') output_format(out, "\\%c", *p);
        else if (*p < 32) output_format(out, "\\u%04x", *p);
        else output_char(out, *p);
    }
    output_char(out, '"');
}

static void number(studio_output *out, double value)
{
    if (isfinite(value)) output_format(out, "%.8g", value);
    else output_text(out, "null");
}

struct rule { const char *name, *status; };
enum { rule_count = 8 };

static void rules(struct rule out[rule_count])
{
    const avas_profile *p = &studio.profile;
    out[0] = (struct rule){ "Design and project band check", "Passed" };
    out[1] = (struct rule){ "Speed limit", "Configured" };
    out[2] = (struct rule){ "Pitch rise", isfinite(p->pitch_min_pct) &&
        isfinite(p->pitch_from_kmh) && isfinite(p->pitch_to_kmh) ? "Passed" : "Open: needs source check" };
    out[3] = (struct rule){ "Low band", isfinite(p->required_low_band_max_hz) ? "Passed" : "Open: needs source check" };
    out[4] = (struct rule){ "Pause rule", p->pause_prohibited < 0 ? "Open: needs source check" :
        p->pause_prohibited ? "Pause prohibited" : "Pause allowed" };
    out[5] = (struct rule){ "Acoustic level", "Physical test needed" };
    out[6] = (struct rule){ "Lower speed bound",
        isfinite(p->speed_min_exclusive_kmh) ? "Configured" : "Open: needs source check" };
    out[7] = (struct rule){ "Acoustic limit",
        isfinite(p->forward_max_dba) ? "Configured" : "Open: needs source check" };
}

static const avas_measurement *spectrum(void)
{
    return studio.actual_valid ? &studio.actual : studio.preview_valid ? &studio.preview : NULL;
}

void studio_status(studio_output *out)
{
    observe();
    const avas_measurement *meter = spectrum();
    const avas_vehicle_signals *vehicle = &studio.vehicle;
    output_format(out, "{\"market\":");
    studio_json_string(out, market_labels[studio.design.market]);
    output_text(out, ",\"name\":");
    studio_json_string(out, studio.design.name);
    output_format(out, ",\"vehicleAvailable\":%s,\"old\":%s,\"speed\":%.3f,\"gear\":%u,"
                 "\"pedal\":%u,\"ready\":%u,\"guard\":%s,\"delay\":",
            studio.have_vehicle ? "true" : "false", vehicle->old ? "true" : "false",
            vehicle->speed_milli_kmh / 1000.0, vehicle->gear, vehicle->pedal_permille,
            vehicle->ready, studio.guard_ns ? "true" : "false");
    studio_json_string(out, studio.delay);
    output_format(out, ",\"delayId\":%" PRIu32 ",\"delayMs\":", studio.id);
    number(out, studio.seen_ns ? (studio.seen_ns - studio.began_ns) / 1e6 : NAN);
    output_format(out, ",\"source\":\"%s\",\"pitch\":", studio.actual_valid ? "File capture" : "Design preview");
    number(out, meter ? meter->pitch_hz : NAN);
    output_text(out, ",\"rms\":");
    number(out, meter ? meter->rms_dbfs : NAN);
    output_text(out, ",\"bands\":[");
    for (size_t i = 0; i < AVAS_BANDS; ++i) {
        if (i) output_char(out, ',');
        output_char(out, '[');
        output_text(out, centers[i]);
        output_char(out, ',');
        number(out, meter ? meter->band_dbfs[i] : NAN);
        output_char(out, ']');
    }
    output_text(out, "],\"rules\":[");
    struct rule rows[rule_count];
    rules(rows);
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; ++i) {
        if (i) output_char(out, ',');
        output_format(out, "[\"%s\",\"%s\"]", rows[i].name, rows[i].status);
    }
    output_text(out, "]}");
}

static void csv_value(studio_output *out, const char *value)
{
    output_char(out, '"');
    if (strchr("=+-@", value[0])) output_char(out, '\'');
    for (const char *p = value; *p; ++p) {
        if (*p == '"') output_char(out, '"');
        output_char(out, *p);
    }
    output_char(out, '"');
}

static void csv_number(studio_output *out, const char *label, double value)
{
    output_format(out, "%s,", label);
    if (isfinite(value)) output_format(out, "%.8g", value);
    else output_text(out, "Unavailable");
    output_char(out, '\n');
}

void studio_sheet(studio_output *out)
{
    observe();
    output_text(out, "Quiet Car Voice design sheet,0.1\nDesign,");
    csv_value(out, studio.design.name);
    output_text(out, "\nMarket,");
    csv_value(out, market_labels[studio.design.market]);
    output_format(out, "\nSource,%s\n", studio.actual_valid ? "File capture" : "Design preview");
    csv_number(out, "Speed km/h", studio.have_vehicle ? studio.vehicle.speed_milli_kmh / 1000.0 : NAN);
    csv_number(out, "Market speed limit km/h", studio.profile.speed_max_kmh);
    csv_number(out, "Drive change observed within ms",
               studio.seen_ns ? (studio.seen_ns - studio.began_ns) / 1e6 : NAN);
    struct rule rows[rule_count];
    rules(rows);
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; ++i)
        output_format(out, "%s,%s\n", rows[i].name, rows[i].status);
    const avas_measurement *meter = spectrum();
    csv_number(out, "Pitch Hz", meter ? meter->pitch_hz : NAN);
    csv_number(out, "Level dBFS", meter ? meter->rms_dbfs : NAN);
    output_text(out, "Band Hz,Level dBFS\n");
    for (size_t i = 0; i < AVAS_BANDS; ++i)
        csv_number(out, centers[i], meter ? meter->band_dbfs[i] : NAN);
}
