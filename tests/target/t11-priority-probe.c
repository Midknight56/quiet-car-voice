#define main t5_main
#include "t5-probe.c"
#undef main

static int check_priority(const char *mode, pid_t pid)
{
    int normal = !strcmp(mode, "normal");
    int expected_policy = normal ? SCHED_RR : SCHED_FIFO;
    int expected_priority = normal ? 10 : AVAS_GUARD_PRIORITY;
    struct sched_param current;
    int policy = sched_getscheduler(pid);
    if (policy == -1 || sched_getparam(pid, &current) == -1) {
        perror("read guard settings");
        return 1;
    }
    if (policy != expected_policy || current.sched_priority != expected_priority) {
        fprintf(stderr, "T11 FAIL: expected %s guard priority %d, observed priority %d\n",
                mode, expected_priority, current.sched_priority);
        return 1;
    }
    printf("T11 guard %s priority %d verified\n", mode, current.sched_priority);
    return 0;
}

static int backup_stamps;
static uint64_t block_index;

static uint64_t takeover_after_stop(uint64_t last)
{
    const uint64_t deadline = now_ns() + SECOND / 2;
    for (;;) {
        uint64_t stamp;
        ssize_t bytes = pread(backup_stamps, &stamp, sizeof stamp, block_index * sizeof stamp);
        require(bytes >= 0, "read backup block stamps");
        if (bytes == sizeof stamp) {
            ++block_index;
            if (stamp >= last) {
                check_backup_capture(block_index - 1);
                return stamp - last;
            }
            continue;
        }
        require(now_ns() < deadline, "observe completed backup block after the engine block");
        sleep_until(now_ns() + 1000000);
    }
}

static int start_engine(void)
{
    int conn = name_open(AVAS_GUARD_NAME, 0);
    require(conn != -1, "open guard connection");
    probe_speed = 5000;
    const uint64_t deadline = now_ns() + SECOND / 2;
    for (;;) {
        uint64_t now = now_ns();
        avas_heartbeat beat = {
            .type = AVAS_BEGIN, .version = AVAS_PROTOCOL, .sent_ns = now,
            .vehicle = { .updated_ns = now, .ready = 1, .gear = AVAS_DRIVE,
                         .speed_milli_kmh = probe_speed }
        };
        if (MsgSend(conn, &beat, sizeof beat, NULL, 0) == 0) return conn;
        require(errno == EBUSY && now < deadline, "guard accepts the replacement engine");
        sleep_until(now + 1000000);
    }
}

/* Use the same seeded stop and engine capture checks as T5. */
static uint64_t stop_and_measure(unsigned blocks, uint64_t delay)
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
        int conn = start_engine();
        uint64_t first = now_ns();
        for (unsigned i = 0; i < max_blocks; ++i) {
            engine->write_start = now_ns();
            uint64_t stamp = write_block(capture, 1);
            engine->stamps[i] = stamp;
            engine->count = i + 1;
            send_pulse(conn, i, 0, 1);
            if (i + 1 == blocks) {
                require(write(record[1], &stamp, sizeof stamp) == sizeof stamp, "send scheduled stop stamp");
                close(record[1]);
            }
            sleep_until(first + (i + 1) * BLOCK_NS);
        }
        _exit(1);
    }
    close(record[1]);
    uint64_t scheduled;
    require(read(record[0], &scheduled, sizeof scheduled) == sizeof scheduled, "read scheduled stop stamp");
    close(record[0]);
    uint64_t when = scheduled + delay;
    const uint64_t final_wait = 1500000;
    if (delay > final_wait) sleep_until(when - final_wait);
    while (now_ns() < when) {}
    int status;
    require(kill(child, SIGKILL) == 0 && waitpid(child, &status, 0) == child &&
            WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL, "stop and reap test engine");
    child = 0;
    require(engine->count >= blocks && engine->count <= max_blocks, "record every completed engine block");
    int capture = open("t5-engine.pcm", O_RDONLY);
    require(capture >= 0, "open stopped engine capture");
    struct stat info;
    require(fstat(capture, &info) == 0, "read stopped engine capture size");
    size_t captured = (size_t)info.st_size / (AVAS_BLOCK_SAMPLES * sizeof(int16_t));
    if (captured == engine->count + 1 && captured <= max_blocks) {
        require(engine->write_start >= engine->stamps[engine->count - 1], "record interrupted write start");
        engine->stamps[engine->count++] = engine->write_start;
        ++bounded;
    }
    require(captured == engine->count, "captured complete blocks match the stamped blocks");
    check_block(capture, engine->count - 1);
    close(capture);
    uint64_t gap = takeover_after_stop(engine->stamps[engine->count - 1]);
    munmap(engine, sizeof *engine);
    ++completed;
    return gap;
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "cpus")) {
        long cpus = sysconf(_SC_NPROCESSORS_ONLN);
        if (cpus < 1) return 1;
        printf("%ld\n", cpus);
        return 0;
    }
    if (argc < 3 || (strcmp(argv[2], "normal") && strcmp(argv[2], "fifo"))) return 2;
    if (argc == 4 && !strcmp(argv[1], "check")) {
        char *end;
        long pid = strtol(argv[3], &end, 10);
        if (*end || pid <= 0 || (long)(pid_t)pid != pid) return 2;
        return check_priority(argv[2], (pid_t)pid);
    }
    if (argc != 3 || strcmp(argv[1], "stops")) return 2;

    setvbuf(stdout, NULL, _IOLBF, 0);
    struct sched_param priority = { .sched_priority = AVAS_ENGINE_PRIORITY };
    require(sched_setscheduler(0, SCHED_FIFO, &priority) == 0, "set test engine priority");
    backup_stamps = open("t11-backup.stamps", O_RDONLY);
    require(backup_stamps >= 0, "open backup block stamps");
    uint32_t seed = UINT32_C(0x4f202612);
    for (unsigned i = 0; i < trials; ++i) {
        unsigned blocks = 1 + next_random(&seed) % 4;
        uint64_t gap = stop_and_measure(blocks, next_random(&seed) % BLOCK_NS);
        printf("STOP,%s,%u,%" PRIu64 "\n", argv[2], completed, gap);
    }
    printf("T11 guard %s complete writes bounded by their start: %u\n", argv[2], bounded);
    close(backup_stamps);
    return 0;
}
