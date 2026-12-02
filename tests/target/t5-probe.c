#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/mman.h>
#include <sys/neutrino.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "dsp.h"

#define SECOND UINT64_C(1000000000)
#define BLOCK_NS (AVAS_FRAMES * SECOND / AVAS_RATE)
#define LIMIT_NS (2 * AVAS_FRAMES * SECOND / AVAS_RATE)
enum { trials = 1000, max_blocks = 128 };
struct engine_record { unsigned count; uint64_t stamps[max_blocks]; volatile uint64_t write_start; };
static unsigned completed, disconnects, timer_wins, interim, overlaps, bounded;
static unsigned kill_over_limit, interim_over_limit;
static uint64_t worst_gap_ns, worst_fault_ns, worst_interim_ns;
static FILE *journal;
static pid_t child;

static void require(int condition, const char *message)
{
    if (condition) return;
    fprintf(stderr, "T5 RED: %s (completed kills=%u, worst gap=%" PRIu64 " ns)\n",
            message, completed, worst_gap_ns);
    if (child > 0) {
        kill(child, SIGKILL);
        waitpid(child, NULL, 0);
    }
    exit(1);
}

static uint64_t now_ns(void)
{
    struct timespec ts;
    require(clock_gettime(CLOCK_MONOTONIC, &ts) == 0, "read block clock");
    return ts.tv_sec * SECOND + ts.tv_nsec;
}

static void sleep_until(uint64_t ns)
{
    const struct timespec until = { .tv_sec = ns / SECOND, .tv_nsec = ns % SECOND };
    int rc;
    do rc = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL); while (rc == EINTR);
    require(rc == 0, "wait for next test action");
}

/* Like the engine, mark blocks where the profile asks for sound (5 to 20 km/h test band). */
static unsigned probe_speed;

static void heartbeat(int conn, unsigned type, unsigned blocks, unsigned speed)
{
    probe_speed = speed;
    uint64_t now = now_ns();
    avas_heartbeat beat = {
        .type = type, .version = AVAS_PROTOCOL, .blocks = blocks, .sent_ns = now,
        .vehicle = { .updated_ns = now, .ready = 1, .gear = AVAS_DRIVE, .speed_milli_kmh = speed }
    };
    require(MsgSend(conn, &beat, sizeof beat, NULL, 0) == 0, "send engine heartbeat");
}

static int connect_engine(unsigned speed)
{
    int conn = name_open(AVAS_GUARD_NAME, 0);
    require(conn != -1, "open guard connection");
    heartbeat(conn, AVAS_BEGIN, 0, speed);
    return conn;
}

static uint64_t write_block(int capture, int audible)
{
    int16_t block[AVAS_BLOCK_SAMPLES] = {0};
    if (audible)
        for (size_t i = 0; i < AVAS_BLOCK_SAMPLES; ++i) block[i] = i % 4 < 2 ? 1024 : -1024;
    require(write(capture, block, sizeof block) == sizeof block, "write test engine block");
    return now_ns();
}

static void send_pulse(int conn, unsigned seq, int old, int audible)
{
    require(MsgSendPulse(conn, AVAS_GUARD_PRIORITY, AVAS_BLOCK_PULSE,
                         (probe_speed > 0 && probe_speed <= 20000 ? avas_block_with_required(avas_block_value(seq, old, audible)) : avas_block_value(seq, old, audible))) == 0, "send completed block pulse");
}

static uint64_t send_block(int conn, unsigned seq, int old, int audible, int capture)
{
    uint64_t stamp = write_block(capture, audible);
    send_pulse(conn, seq, old, audible);
    return stamp;
}

static int open_capture(void)
{
    int fd = open("t5-engine.pcm", O_CREAT | O_TRUNC | O_RDWR, 0600);
    require(fd >= 0, "open test engine capture");
    return fd;
}

static void check_block(int fd, uint64_t index)
{
    int16_t samples[AVAS_BLOCK_SAMPLES];
    ssize_t bytes = pread(fd, samples, sizeof samples, index * sizeof samples);
    require(bytes == sizeof samples, "read complete captured block");
    int audible = 0;
    for (size_t i = 0; i < AVAS_BLOCK_SAMPLES; ++i) audible |= samples[i] != 0;
    require(audible, "captured block contains sound");
}

static int next_event(char *line, size_t size, uint64_t deadline)
{
    do {
        clearerr(journal);
        while (fgets(line, size, journal))
            if (!strncmp(line, "guard backup ", 13) || !strcmp(line, "guard restored\n") ||
                !strcmp(line, "guard disconnected\n")) return 1;
        if (now_ns() >= deadline) return 0;
        sleep_until(now_ns() + 1000000);
    } while (1);
}

static void expect_restore(void)
{
    char line[128];
    require(next_event(line, sizeof line, now_ns() + SECOND / 2) &&
            !strcmp(line, "guard restored\n"), "engine block restores tracking");
}

static void check_backup_capture(uint64_t index)
{
    int fd = open("t5-backup.pcm", O_RDONLY);
    require(fd >= 0, "open backup capture");
    struct stat info;
    uint64_t deadline = now_ns() + SECOND / 2;
    const uint64_t end = (index + 1) * AVAS_BLOCK_SAMPLES * sizeof(int16_t);
    do {
        require(fstat(fd, &info) == 0, "check backup capture size");
        if ((uint64_t)info.st_size >= end) break;
        require(now_ns() < deadline, "first backup block reaches capture file");
        sleep_until(now_ns() + 1000000);
    } while (1);
    check_block(fd, index);
    close(fd);
}

static void read_backup(const char *line, char reason[24], uint64_t *stamp)
{
    uint64_t index;
    require(sscanf(line, "guard backup %23s completed_ns=%" SCNu64 " block=%" SCNu64,
                   reason, stamp, &index) == 3, "read first backup block stamp");
    check_backup_capture(index);
}

static int record_gap(const char *reason, uint64_t gap, uint64_t *worst)
{
    if (gap > *worst) *worst = gap;
    if (gap > LIMIT_NS)
        fprintf(stderr, "Backup gap: %s, %" PRIu64 " ns, limit=%" PRIu64 " ns\n", reason, gap, LIMIT_NS);
    return gap > LIMIT_NS;
}

static void expect_backup(const char *expected, uint64_t last)
{
    char line[128], reason[24];
    uint64_t stamp;
    if (!next_event(line, sizeof line, now_ns() + SECOND / 2)) {
        snprintf(line, sizeof line, "missing backup event for %s", expected);
        require(0, line);
    }
    read_backup(line, reason, &stamp);
    require(!strcmp(reason, expected), "expected backup reason");
    require(stamp >= last, "backup follows an audible engine block");
    require(!record_gap(reason, stamp - last, &worst_fault_ns), "fault gap fits within two blocks");
}

static void faults(void)
{
    int capture = open_capture();
    int conn = connect_engine(5000);
    uint64_t stamp = send_block(conn, 0, 0, 1, capture);
    expect_backup("timeout", stamp);
    stamp = send_block(conn, 1, 0, 1, capture);
    expect_restore();
    sleep_until(stamp + BLOCK_NS);
    send_block(conn, 2, 0, 0, capture);
    expect_backup("silence", stamp);
    stamp = send_block(conn, 3, 0, 1, capture);
    expect_restore();
    sleep_until(stamp + BLOCK_NS);
    stamp = send_block(conn, 4, 1, 1, capture);
    sleep_until(stamp + BLOCK_NS);
    send_block(conn, 5, 1, 0, capture);
    expect_backup("stale", stamp);
    send_block(conn, 6, 0, 1, capture);
    expect_restore();
    heartbeat(conn, AVAS_STATUS, 7, 0);
    send_block(conn, 7, 0, 0, capture);
    heartbeat(conn, AVAS_END, 8, 0);
    require(name_close(conn) == 0, "close completed engine connection");
    char line[128];
    require(!next_event(line, sizeof line, now_ns() + 4 * BLOCK_NS), "stationary silence and end are quiet");
    close(capture);
}

static uint64_t write_vehicle(int fd, unsigned speed, enum avas_gear gear)
{
    const avas_vehicle_signals sample = { .ready = 1, .gear = gear, .speed_milli_kmh = speed };
    uint64_t started = now_ns();
    require(write(fd, &sample, sizeof sample) == sizeof sample, "write test vehicle record");
    return started;
}

static void quiet_after_stop(void)
{
    int vehicle = open(AVAS_VEHICLE_PATH, O_WRONLY);
    require(vehicle >= 0, "open test vehicle");
    write_vehicle(vehicle, 30000, AVAS_DRIVE);
    int conn = connect_engine(30000);
    int capture = open_capture();
    send_block(conn, 0, 0, 0, capture);
    require(name_close(conn) == 0, "disconnect silent engine above band");
    close(capture);

    char line[128], reason[24];
    require(next_event(line, sizeof line, now_ns() + SECOND / 2) &&
            !strcmp(line, "guard disconnected\n"), "observe silent engine disconnect");
    require(!next_event(line, sizeof line, now_ns() + 4 * BLOCK_NS), "no backup above the band");
    write_vehicle(vehicle, 20000, AVAS_PARK);
    require(!next_event(line, sizeof line, now_ns() + 4 * BLOCK_NS), "no backup while parked");

    write_vehicle(vehicle, 30000, AVAS_DRIVE);
    require(!next_event(line, sizeof line, now_ns() + 4 * BLOCK_NS), "no backup back above the band");
    uint64_t entered = write_vehicle(vehicle, 20000, AVAS_DRIVE);
    uint64_t stamp;
    require(next_event(line, sizeof line, now_ns() + SECOND / 2), "backup starts after speed enters the band");
    read_backup(line, reason, &stamp);
    require((!strcmp(reason, "disconnect") || !strcmp(reason, "timeout")) && stamp >= entered,
            "backup follows fresh vehicle record");
    uint64_t worst = 0;
    require(!record_gap("vehicle enters band", stamp - entered, &worst), "vehicle gap fits within two blocks");
    printf("T5 vehicle after engine stop: above band quiet, park quiet, backup gap=%" PRIu64
           " ns limit=%" PRIu64 " ns\n", worst, LIMIT_NS);
    close(vehicle);
}

static void measure_kill(const struct engine_record *engine, uint64_t kill_started)
{
    if (completed > 0) expect_restore();
    char line[128], reason[24];
    uint64_t stamp = 0;
    for (;;) {
        require(next_event(line, sizeof line, now_ns() + SECOND / 2), "observe killed engine disconnect");
        if (!strcmp(line, "guard disconnected\n")) break;
        if (!strcmp(line, "guard restored\n")) {
            require(stamp > 0 && !strcmp(reason, "timeout"), "interim backup was a timeout");
            unsigned previous = engine->count;
            while (previous && engine->stamps[previous - 1] > stamp) --previous;
            if (previous)
                interim_over_limit += record_gap(reason, stamp - engine->stamps[previous - 1], &worst_interim_ns);
            ++interim;
            stamp = 0;
            continue;
        }
        require(stamp == 0, "one backup start per episode");
        read_backup(line, reason, &stamp);
    }
    require(stamp > 0, "backup is active at disconnect");
    if (!strcmp(reason, "disconnect")) ++disconnects;
    else if (!strcmp(reason, "timeout")) ++timer_wins;
    else require(0, "kill starts backup by disconnect or timeout");

    uint64_t last = engine->stamps[engine->count - 1];
    if (stamp < last) ++overlaps;
    if (record_gap(reason, stamp >= last ? stamp - last : 0, &worst_gap_ns)) {
        fprintf(stderr, "T5 kill %u: engine_ns=%" PRIu64 " kill_ns=%" PRIu64 " backup_ns=%" PRIu64 "\n",
                completed + 1, last, kill_started, stamp);
        ++kill_over_limit;
    }
}

static void kill_trial(unsigned blocks, uint64_t delay)
{
    struct engine_record *engine = mmap(NULL, sizeof *engine, PROT_READ | PROT_WRITE,
                                        MAP_ANON | MAP_SHARED, -1, 0);
    require(engine != MAP_FAILED, "share engine block stamps");
    int record[2];
    require(pipe(record) == 0, "open engine stamp pipe");
    child = fork();
    require(child != -1, "start test engine process");
    if (child == 0) {
        close(record[0]);
        int capture = open_capture();
        int conn = connect_engine(5000);
        uint64_t first = now_ns();
        for (unsigned i = 0; i < max_blocks; ++i) {
            engine->write_start = now_ns();
            uint64_t stamp = write_block(capture, 1);
            engine->stamps[i] = stamp;
            engine->count = i + 1;
            send_pulse(conn, i, 0, 1);
            if (i + 1 == blocks) {
                require(write(record[1], &stamp, sizeof stamp) == sizeof stamp, "send scheduled kill stamp");
                close(record[1]);
            }
            sleep_until(first + (i + 1) * BLOCK_NS);
        }
        _exit(1);
    }
    close(record[1]);
    uint64_t scheduled;
    require(read(record[0], &scheduled, sizeof scheduled) == sizeof scheduled, "read scheduled kill stamp");
    close(record[0]);
    uint64_t when = scheduled + delay;
    const uint64_t final_wait = 1500000;
    if (delay > final_wait) sleep_until(when - final_wait);
    /* Keep the last part of the seeded delay independent of sleep rounding. */
    uint64_t kill_started;
    do kill_started = now_ns(); while (kill_started < when);
    int status;
    require(kill(child, SIGKILL) == 0 && waitpid(child, &status, 0) == child &&
            WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL, "kill and reap test engine");
    child = 0;
    require(engine->count >= blocks && engine->count <= max_blocks, "record every completed engine block");
    int capture = open("t5-engine.pcm", O_RDONLY);
    require(capture >= 0, "open killed engine capture");
    struct stat info;
    require(fstat(capture, &info) == 0, "read killed engine capture size");
    size_t captured = (size_t)info.st_size / (AVAS_BLOCK_SAMPLES * sizeof(int16_t));
    if (captured == engine->count + 1 && captured <= max_blocks) {
        /* A complete write may reach the file before the process can log its end. */
        require(engine->write_start >= engine->stamps[engine->count - 1], "record interrupted write start");
        engine->stamps[engine->count++] = engine->write_start;
        ++bounded;
    }
    require(captured == engine->count, "captured complete blocks match the stamped blocks");
    check_block(capture, engine->count - 1);
    close(capture);
    measure_kill(engine, kill_started);
    munmap(engine, sizeof *engine);
    ++completed;
}

static uint32_t next_random(uint32_t *seed)
{
    *seed ^= *seed << 13;
    *seed ^= *seed >> 17;
    *seed ^= *seed << 5;
    return *seed;
}

int main(int argc, char **argv)
{
    if (argc > 2 || (argc == 2 && strcmp(argv[1], "band"))) return 2;
    setvbuf(stdout, NULL, _IOLBF, 0);
    struct sched_param priority = { .sched_priority = AVAS_ENGINE_PRIORITY };
    require(sched_setscheduler(0, SCHED_FIFO, &priority) == 0, "set test engine priority");
    journal = fopen("t5-guard.log", "r");
    require(journal != NULL, "open guard event log");
    if (argc == 2) {
        quiet_after_stop();
        fclose(journal);
        return 0;
    }
    puts("T5 measures block completion time stamps from two files, with separate captures.");
    puts("If a complete write loses its end stamp at kill, T5 uses its start to bound the gap.");
    faults();
    printf("T5 timeout, silence and stale input: worst gap=%" PRIu64 " ns\n", worst_fault_ns);
    uint32_t seed = UINT32_C(0x4f202612);
    for (unsigned i = 0; i < trials; ++i) {
        unsigned blocks = 1 + next_random(&seed) % 4;
        kill_trial(blocks, next_random(&seed) % BLOCK_NS);
    }
    int conn = connect_engine(5000);
    int capture = open_capture();
    send_block(conn, 0, 0, 1, capture);
    expect_restore();
    heartbeat(conn, AVAS_END, 1, 5000);
    require(name_close(conn) == 0, "close replacement engine connection");
    close(capture);
    printf("T5 kills: completed=%u seed=0x4f202612 worst gap=%" PRIu64
           " ns limit=%" PRIu64 " ns\n", completed, worst_gap_ns, LIMIT_NS);
    printf("T5 kill starts: disconnect=%u timer=%u overlaps=%u over limit=%u\n",
           disconnects, timer_wins, overlaps, kill_over_limit);
    printf("T5 complete writes bounded by their start=%u\n", bounded);
    printf("T5 switches with the engine still running: count=%u worst gap=%" PRIu64 " ns over limit=%u\n",
           interim, worst_interim_ns, interim_over_limit);
    require(disconnects > 0, "disconnect starts the backup");
    require(kill_over_limit == 0, "all kill gaps fit within two blocks");
    fclose(journal);
    return 0;
}
