#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <math.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/dispatch.h>
#include <sys/iomsg.h>
#include <sys/neutrino.h>
#include "sink.h"

#pragma weak avas_measure
#pragma weak avas_pitch_slope

#define REQUIRE(expr) do { \
    if (!(expr)) { fprintf(stderr, "T4 RED: %s\n", #expr); return 1; } \
} while (0)

static int guard_probe(void)
{
    name_attach_t *name = name_attach(NULL, AVAS_GUARD_NAME, 0);
    REQUIRE(name != NULL);
    puts("ready");
    fflush(stdout);
    int owner = -1;
    size_t count = 0;
    unsigned errors = 0;
    char flags[1024] = {0};
    for (;;) {
        union { uint16_t type; struct _pulse pulse; avas_heartbeat beat; } message;
        struct _msg_info info;
        rcvid_t id = MsgReceive(name->chid, &message, sizeof message, &info);
        if (id == -1 && errno == EINTR) continue;
        REQUIRE(id >= 0);
        if (id == 0) {
            if (message.pulse.code == _PULSE_CODE_DISCONNECT) {
                if (message.pulse.scoid == owner) {
                    printf("disconnect %u %s\n", errors, flags);
                    fflush(stdout);
                    owner = -1;
                }
                ConnectDetach(message.pulse.scoid);
            } else if (message.pulse.code == AVAS_BLOCK_PULSE && message.pulse.scoid == owner) {
                const uint32_t value = message.pulse.value.sival_int;
                REQUIRE(count < sizeof flags - 1);
                errors += avas_block_seq(value) != count || value >> 27 != 0;
                flags[count++] = '0' + avas_block_old(value) + 2 * avas_block_audible(value) +
                                 4 * avas_block_required(value);
                flags[count] = '\0';
            }
        } else if (message.type == _IO_CONNECT) {
            MsgReply(id, 0, NULL, 0);
        } else if (info.msglen != sizeof message.beat || message.beat.version != AVAS_PROTOCOL) {
            MsgError(id, EPROTO);
        } else if (message.type == AVAS_BEGIN && owner == -1) {
            errors = message.beat.blocks != 0;
            flags[0] = '\0';
            count = 0;
            owner = info.scoid;
            MsgReply(id, 0, NULL, 0);
        } else if (message.type == AVAS_END && owner == info.scoid) {
            errors += message.beat.blocks != count;
            printf("end %u %s\n", errors, flags);
            fflush(stdout);
            owner = -1;
            MsgReply(id, 0, NULL, 0);
        } else {
            MsgError(id, EINVAL);
        }
    }
}

static int sample_probe(char *speed, int repeat)
{
    const avas_vehicle_signals sample = {
        .speed_milli_kmh = strtoul(speed, NULL, 10), .gear = AVAS_DRIVE, .ready = 1
    };
    const int fd = open(AVAS_VEHICLE_PATH, O_WRONLY);
    REQUIRE(fd >= 0);
    do {
        REQUIRE(write(fd, &sample, sizeof sample) == sizeof sample);
        if (repeat) {
            const struct timespec delay = { .tv_nsec = 50000000 };
            nanosleep(&delay, NULL);
        }
    } while (repeat);
    close(fd);
    return 0;
}

static int read_one_block(const char *path, const char *capture)
{
    const struct sched_param priority = { .sched_priority = AVAS_GUARD_PRIORITY };
    REQUIRE(sched_setscheduler(0, SCHED_FIFO, &priority) == 0);
    int reader = open(path, O_RDONLY);
    REQUIRE(reader >= 0);
    int16_t block[AVAS_BLOCK_SAMPLES];
    size_t received = 0;
    while (received < sizeof block) {
        ssize_t bytes = read(reader, (char *)block + received, sizeof block - received);
        if (bytes < 0 && errno == EINTR) continue;
        REQUIRE(bytes > 0);
        received += bytes;
    }
    REQUIRE(close(reader) == 0);
    FILE *file = fopen(capture, "wb");
    REQUIRE(file != NULL);
    REQUIRE(fwrite(block, sizeof block, 1, file) == 1);
    REQUIRE(fclose(file) == 0);
    return 0;
}

static int verify(const char *mode, const char *capture, const char *pulse_path,
                  const char *report_path, int seconds)
{
    const int fault = !strcmp(mode, "error");
    const int silence = !strcmp(mode, "silence");
    const int stale = !strcmp(mode, "stale");
    FILE *pulses = fopen(pulse_path, "r");
    REQUIRE(pulses != NULL);
    char outcome[16], flags[1024];
    unsigned errors;
    const int read_pulses = fscanf(pulses, "%15s %u %1023s", outcome, &errors, flags);
    fclose(pulses);
    REQUIRE(read_pulses == 3 && !errors);
    REQUIRE(!strcmp(outcome, fault ? "disconnect" : "end"));
    const size_t blocks = strlen(flags);
    REQUIRE(blocks == (fault ? 1u : ((size_t)seconds * AVAS_RATE + AVAS_FRAMES - 1) / AVAS_FRAMES));
    if (!fault) {
        FILE *report = fopen(report_path, "r");
        REQUIRE(report != NULL);
        uint32_t done, late;
        uint64_t worst;
        const int fields = fscanf(report,
            "engine blocks=%" SCNu32 " speed_milli_kmh=%*u elapsed_ns=%*[0-9] late_blocks=%" SCNu32
            " worst_late_ns=%" SCNu64, &done, &late, &worst);
        fclose(report);
        REQUIRE(fields == 3 && done == blocks && late <= done);
        REQUIRE((late == 0) == (worst == 0));
    }

    FILE *pcm = fopen(capture, "rb");
    REQUIRE(pcm != NULL);
    size_t stale_blocks = 0;
    for (size_t i = 0; i < blocks; ++i) {
        int16_t block[AVAS_BLOCK_SAMPLES];
        REQUIRE(fread(block, sizeof *block, AVAS_BLOCK_SAMPLES, pcm) == AVAS_BLOCK_SAMPLES);
        int audible = 0;
        for (size_t j = 0; j < AVAS_BLOCK_SAMPLES; ++j) audible |= block[j] != 0;
        const int old = (flags[i] - '0') & 1;
        REQUIRE(((flags[i] - '0') & 3) == old + 2 * audible);
        /* The profile asks for sound in every case except the silent one (above the top speed). */
        REQUIRE(((flags[i] - '0') >> 2) == !silence);
        REQUIRE(audible == !silence);
        if (old) ++stale_blocks;
        else REQUIRE(stale_blocks == 0);
    }
    REQUIRE(fgetc(pcm) == EOF && !ferror(pcm));
    fclose(pcm);
    REQUIRE(stale ? stale_blocks > 0 && stale_blocks < blocks : stale_blocks == 0);
    return 0;
}

static int sheet(void)
{
    if (!avas_measure || !avas_pitch_slope) {
        puts("T4 RED: pitch and band sheet awaits 4-C meter");
        return 1;
    }
    static int16_t samples[AVAS_RATE * AVAS_CHANNELS];
    double pitches[4];
    for (int i = 0; i < 4; ++i) {
        const int speed = 5 + i * 5;
        char path[32];
        snprintf(path, sizeof path, "t4-%d.pcm", speed);
        FILE *pcm = fopen(path, "rb");
        REQUIRE(pcm != NULL);
        size_t frames = fread(samples, sizeof *samples * AVAS_CHANNELS, AVAS_RATE, pcm);
        fclose(pcm);
        REQUIRE(frames == AVAS_RATE);
        avas_measurement value;
        REQUIRE(avas_measure(samples, frames, &value) == 0);
        pitches[i] = value.pitch_hz;
        const double increase_db = 0.1 * (speed - 5);
        const double band_250 = value.band_dbfs[11], band_1000 = value.band_dbfs[17];
        printf("T4 sheet %d km/h pitch=%.2f Hz 250 Hz=%.2f dBFS 1000 Hz=%.2f dBFS\n",
               speed, value.pitch_hz, band_250, band_1000);
        REQUIRE(fabs(value.pitch_hz - 240.0 * (1.0 + 0.01 * (speed - 5))) <= 2.0);
        REQUIRE(fabs(band_250 - (-18.0 + increase_db)) <= 0.5);
        REQUIRE(fabs(band_1000 - (-27.0 + increase_db)) <= 0.5);
    }
    const double slope = avas_pitch_slope(pitches[0], pitches[3], 5, 20);
    REQUIRE(isfinite(slope) && slope >= 0.8 && slope <= 1.2);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "guard")) return guard_probe();
    if (argc == 4 && !strcmp(argv[1], "sample")) return sample_probe(argv[2], !strcmp(argv[3], "repeat"));
    if (argc == 4 && !strcmp(argv[1], "read-one")) return read_one_block(argv[2], argv[3]);
    if (argc == 7 && !strcmp(argv[1], "verify")) return verify(argv[2], argv[3], argv[4], argv[5], atoi(argv[6]));
    if (argc == 2 && !strcmp(argv[1], "sheet")) return sheet();
    if (argc == 2 && !strcmp(argv[1], "sound")) {
        REQUIRE(avas_sound_sink_open(NULL) == NULL && errno == ENOTSUP);
        puts("T4 PASS: sound sink reports unavailable");
        return 0;
    }
    return 2;
}
