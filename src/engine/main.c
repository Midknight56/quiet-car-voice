#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <sys/dispatch.h>
#include <sys/mman.h>
#include <sys/neutrino.h>
#include "avas_wait.h"
#include "block_report.h"
#include "runmask.h"
#include "session.h"
#include "sink.h"

struct session_report {
    uint64_t elapsed_ns, worst_late_ns, worst_wake_ns;
    uint32_t late_blocks;
    struct avas_late_block *records;
};

static uint64_t now_ns(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == -1) { perror("engine clock"); exit(1); }
    return (uint64_t)ts.tv_sec * AVAS_SECOND_NS + ts.tv_nsec;
}

static int read_vehicle(int fd, avas_vehicle_signals *vehicle)
{
    ssize_t bytes;
    do bytes = read(fd, vehicle, sizeof *vehicle); while (bytes < 0 && errno == EINTR);
    if (bytes == sizeof *vehicle) return 0;
    if (bytes >= 0) errno = EPROTO;
    return -1;
}

static int report_error(const char *where)
{
    perror(where);
    return -1;
}

static int load_design(const char *path, const char *profile_path,
                       avas_design *design, avas_profile *profile)
{
    char why[256];
    if (avas_design_read(path, design, why, sizeof why) != 0) {
        fprintf(stderr, "design refused: %s\n", why);
        return -1;
    }
    if (!profile_path)
        profile_path = design->market == AVAS_UN_01
            ? "profiles/un_r138_01.profile" : "profiles/us_fmvss_141.profile";
    if (avas_profile_read(profile_path, profile, why, sizeof why) != 0 ||
        avas_check(design, profile, why, sizeof why) != 0) {
        fprintf(stderr, "design refused: %s\n", why);
        return -1;
    }
    return 0;
}

static int render_session(int vehicle_fd, int coid, avas_sink *sink, unsigned seconds,
                          const avas_design *design, const avas_profile *profile,
                          avas_heartbeat *beat, struct session_report *report)
{
    if (read_vehicle(vehicle_fd, &beat->vehicle) == -1) return report_error("read vehicle");
    beat->sent_ns = now_ns();
    if (MsgSend(coid, beat, sizeof *beat, NULL, 0) == -1) return report_error("begin session");
    const uint64_t start = now_ns();
    const uint64_t stop = start + seconds * AVAS_SECOND_NS;
    const uint32_t blocks = (seconds * AVAS_RATE + AVAS_FRAMES - 1) / AVAS_FRAMES;
    avas_audio_session audio = {0};
    if (!beat->vehicle.old)
        audio.last_fresh = beat->vehicle;
    int16_t block[AVAS_BLOCK_SAMPLES];
    uint64_t woke = start, wake_due = start;
    unsigned cpu = report->records ? SchedGetCpuNum() : 0;
    while (beat->blocks < blocks) {
        const uint64_t deadline = avas_block_deadline(start, beat->blocks + 1);
        if (read_vehicle(vehicle_fd, &beat->vehicle) == -1) return report_error("read vehicle");
        const bool audible = avas_session_block(&audio, design, profile, &beat->vehicle, block);
        if (sink->write(sink, block) == -1) return report_error("write capture");
        const uint64_t completed = now_ns();
        const uint64_t late = avas_block_lateness(completed, deadline);
        if (late) {
            if (report->records)
                report->records[report->late_blocks] = avas_block_record(beat->blocks + 1, cpu,
                                                                          woke, wake_due, completed, deadline);
            ++report->late_blocks;
        }
        if (late > report->worst_late_ns) report->worst_late_ns = late;

        uint32_t value = avas_block_value(beat->blocks, beat->vehicle.old, audible);
        if (avas_session_required(&audio, design, profile))
            value = avas_block_with_required(value);
        ++beat->blocks;
        if (MsgSendPulse(coid, AVAS_GUARD_PRIORITY, AVAS_BLOCK_PULSE, value) == -1)
            return report_error("send block pulse");

        const uint64_t wake_ns = deadline < stop ? deadline : stop;
        const struct timespec wake = {
            .tv_sec = wake_ns / AVAS_SECOND_NS, .tv_nsec = wake_ns % AVAS_SECOND_NS
        };
        int rc;
        do rc = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &wake, NULL); while (rc == EINTR);
        if (rc) { errno = rc; return report_error("wait for block"); }
        if (report->records && beat->blocks < blocks) {
            woke = now_ns();
            cpu = SchedGetCpuNum();
            wake_due = wake_ns;
            const uint64_t delay = avas_block_lateness(woke, wake_due);
            if (delay > report->worst_wake_ns) report->worst_wake_ns = delay;
        }
    }
    beat->sent_ns = now_ns();
    report->elapsed_ns = beat->sent_ns - start;
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 3 || argc > 5) {
        fprintf(stderr, "usage: avas-engine OUTPUT.pcm|pcm:DEVICE SECONDS [DESIGN [PROFILE]]\n"
                        "       AVAS_RUNMASK=MASK (decimal or 0x hex), AVAS_BLOCK_REPORT=PATH\n");
        return 2;
    }
    char *end;
    long seconds = strtol(argv[2], &end, 10);
    if (*end || seconds < 1 || seconds > 3600) return 2;
    avas_design design;
    avas_profile profile;
    if (argc >= 4 && load_design(argv[3], argc == 5 ? argv[4] : NULL, &design, &profile))
        return 1;
    if (avas_set_runmask(getenv("AVAS_RUNMASK"), avas_apply_runmask) == -1) {
        perror("engine AVAS_RUNMASK"); return 1;
    }
    const char *record_path = getenv("AVAS_BLOCK_REPORT");
    struct session_report report = {0};
    if (record_path) {
        const unsigned blocks = (seconds * AVAS_RATE + AVAS_FRAMES - 1) / AVAS_FRAMES;
        report.records = calloc(blocks, sizeof *report.records);
        if (!report.records) { perror("allocate block report"); return 1; }
    }

    struct sigaction ignore_pipe = { .sa_handler = SIG_IGN };
    sigemptyset(&ignore_pipe.sa_mask);
    if (sigaction(SIGPIPE, &ignore_pipe, NULL) == -1) { perror("capture signal"); return 1; }
    if (mlockall(MCL_CURRENT | MCL_FUTURE) == -1) { perror("engine memory lock"); return 1; }
    struct sched_param param = { .sched_priority = AVAS_ENGINE_PRIORITY };
    if (sched_setscheduler(0, SCHED_FIFO, &param) == -1) { perror("engine priority"); return 1; }
    int fd = avas_wait_open(AVAS_VEHICLE_PATH, O_RDONLY, AVAS_WAIT_MS);
    if (fd == -1) { perror("open vehicle"); return 1; }
    int coid = avas_wait_name_open(AVAS_GUARD_NAME, AVAS_WAIT_MS);
    if (coid == -1) { perror("open guard"); close(fd); return 1; }
    avas_sink *sink = avas_sink_open_output(argv[1]);
    if (!sink) { perror("open capture"); name_close(coid); close(fd); return 1; }

    avas_heartbeat beat = { .type = AVAS_BEGIN, .version = AVAS_PROTOCOL };
    int rc = render_session(fd, coid, sink, (unsigned)seconds,
                            argc >= 4 ? &design : NULL, &profile, &beat, &report);
    if (sink->close(sink)) { perror("close capture"); rc = -1; }
    if (!rc) {
        beat.type = AVAS_END;
        if (MsgSend(coid, &beat, sizeof beat, NULL, 0) == -1) { perror("end session"); rc = -1; }
    }
    name_close(coid);
    close(fd);
    if (rc) return 1;
    if (record_path) {
        FILE *file = fopen(record_path, "w");
        if (!file) { perror("open block report"); return 1; }
        rc = avas_write_late_blocks(file, report.records, report.late_blocks);
        if (fclose(file) == EOF) rc = -1;
        free(report.records);
        if (rc) { perror("write block report"); return 1; }
        printf("engine worst_wake_ns=%" PRIu64 "\n", report.worst_wake_ns);
    }
    printf("engine blocks=%" PRIu32 " speed_milli_kmh=%" PRIu32 " elapsed_ns=%" PRIu64
           " late_blocks=%" PRIu32 " worst_late_ns=%" PRIu64 "\n",
           beat.blocks, beat.vehicle.speed_milli_kmh, report.elapsed_ns,
           report.late_blocks, report.worst_late_ns);
    return 0;
}
