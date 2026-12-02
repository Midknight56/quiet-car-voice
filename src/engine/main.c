#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include "sink.h"

#define SECOND UINT64_C(1000000000)

static uint64_t now_ns(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == -1) { perror("engine clock"); exit(1); }
    return (uint64_t)ts.tv_sec * SECOND + ts.tv_nsec;
}

static int read_vehicle(int fd, avas_vehicle_signals *vehicle)
{
    ssize_t bytes;
    do bytes = read(fd, vehicle, sizeof *vehicle); while (bytes < 0 && errno == EINTR);
    if (bytes == sizeof *vehicle) return 0;
    if (bytes >= 0) errno = EPROTO;
    return -1;
}

static int render_session(int vehicle_fd, int coid, avas_sink *sink, unsigned seconds,
                          avas_heartbeat *beat, uint64_t *elapsed)
{
    if (read_vehicle(vehicle_fd, &beat->vehicle) == -1) return -1;
    beat->sent_ns = now_ns();
    if (MsgSend(coid, beat, sizeof *beat, NULL, 0) == -1) return -1;
    const uint64_t start = now_ns();
    const uint64_t stop = start + seconds * SECOND;
    int16_t block[AVAS_BLOCK_SAMPLES];
    do {
        if (read_vehicle(vehicle_fd, &beat->vehicle) == -1) return -1;
        avas_silence(block);
        if (sink->write(sink, block) == -1) return -1;
        uint32_t value = avas_block_value(beat->blocks, beat->vehicle.old, 0);
        if (MsgSendPulse(coid, AVAS_GUARD_PRIORITY, AVAS_BLOCK_PULSE, value) == -1) return -1;
        ++beat->blocks;
        uint64_t deadline = start + (uint64_t)beat->blocks * AVAS_FRAMES * SECOND / AVAS_RATE;
        if (deadline > stop) deadline = stop;
        struct timespec wake = { .tv_sec = deadline / SECOND, .tv_nsec = deadline % SECOND };
        int rc;
        do rc = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &wake, NULL); while (rc == EINTR);
        if (rc) { errno = rc; return -1; }
        beat->sent_ns = now_ns();
    } while (beat->sent_ns < stop);
    *elapsed = beat->sent_ns - start;
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 3) { fprintf(stderr, "usage: avas-engine OUTPUT.pcm SECONDS\n"); return 2; }
    char *end;
    long seconds = strtol(argv[2], &end, 10);
    if (*end || seconds < 1 || seconds > 3600) return 2;
    struct sched_param param = { .sched_priority = AVAS_ENGINE_PRIORITY };
    if (sched_setscheduler(0, SCHED_FIFO, &param) == -1) { perror("engine priority"); return 1; }
    int fd = open(AVAS_VEHICLE_PATH, O_RDONLY);
    if (fd == -1) { perror("open vehicle"); return 1; }
    int coid = name_open(AVAS_GUARD_NAME, 0);
    if (coid == -1) { perror("open guard"); close(fd); return 1; }
    avas_sink *sink = avas_file_sink_open(argv[1]);
    if (!sink) { perror("open capture"); name_close(coid); close(fd); return 1; }

    avas_heartbeat beat = { .type = AVAS_BEGIN, .version = AVAS_PROTOCOL };
    uint64_t elapsed = 0;
    int rc = render_session(fd, coid, sink, (unsigned)seconds, &beat, &elapsed);
    if (rc) perror("engine session");
    if (sink->close(sink)) { perror("close capture"); rc = -1; }
    if (!rc) {
        beat.type = AVAS_END;
        if (MsgSend(coid, &beat, sizeof beat, NULL, 0) == -1) { perror("end session"); rc = -1; }
    }
    name_close(coid);
    close(fd);
    if (rc) return 1;
    printf("engine blocks=%" PRIu32 " speed_milli_kmh=%" PRIu32 " elapsed_ns=%" PRIu64 "\n",
           beat.blocks, beat.vehicle.speed_milli_kmh, elapsed);
    return 0;
}
