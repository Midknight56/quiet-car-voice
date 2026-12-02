#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "avas_msgs.h"

#define REQUIRE(expr) do { \
    if (!(expr)) { fprintf(stderr, "T3 RED: %s\n", #expr); return 1; } \
} while (0)

static uint64_t now_ns(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == -1) return 0;
    return (uint64_t)ts.tv_sec * 1000000000u + ts.tv_nsec;
}

static void sleep_ns(long ns)
{
    struct timespec delay = { .tv_nsec = ns };
    while (nanosleep(&delay, &delay) == -1 && errno == EINTR) {}
}

static bool at(const avas_vehicle_signals *sample, uint32_t speed, uint8_t gear,
               uint16_t pedal, uint8_t ready)
{
    return sample->speed_milli_kmh == speed && sample->gear == gear &&
           sample->pedal_permille == pedal && sample->ready == ready;
}

static int check_device(int fd, int writer, uint64_t *last_stamp)
{
    avas_vehicle_signals input = {
        .updated_ns = UINT64_MAX, .speed_milli_kmh = 8750, .gear = AVAS_REVERSE,
        .pedal_permille = 250, .ready = 1, .old = 1
    };
    memset(input.reserved, 0xff, sizeof input.reserved);
    const uint64_t start = now_ns();
    REQUIRE(start != 0);
    REQUIRE(write(writer, &input, sizeof input) == sizeof input);
    avas_vehicle_signals current;
    REQUIRE(read(fd, &current, sizeof current) == sizeof current);
    REQUIRE(at(&current, 8750, AVAS_REVERSE, 250, 1));
    REQUIRE(current.updated_ns >= start && current.updated_ns <= now_ns());
    REQUIRE(current.old == 0);
    const uint8_t zero[sizeof current.reserved] = {0};
    REQUIRE(memcmp(current.reserved, zero, sizeof zero) == 0);
    REQUIRE(read(fd, &current, sizeof current - 1) == -1 && errno == EMSGSIZE);
    const avas_vehicle_signals accepted = current;

    REQUIRE(write(writer, &input, sizeof input - 1) == -1 && errno == EMSGSIZE);
    char oversized[512] = {0};
    REQUIRE(write(writer, oversized, sizeof oversized) == -1 && errno == EMSGSIZE);
    input.gear = AVAS_NEUTRAL + 1;
    REQUIRE(write(writer, &input, sizeof input) == -1 && errno == EINVAL);
    input.gear = AVAS_REVERSE;
    input.pedal_permille = 1001;
    REQUIRE(write(writer, &input, sizeof input) == -1 && errno == EINVAL);
    input.pedal_permille = 250;
    input.ready = 2;
    REQUIRE(write(writer, &input, sizeof input) == -1 && errno == EINVAL);
    REQUIRE(read(fd, &current, sizeof current) == sizeof current);
    REQUIRE(memcmp(&accepted, &current, sizeof current) == 0);

    /* Expiry is one second from the last accepted write. Allow a margin. */
    while (now_ns() - accepted.updated_ns < 1100000000u) sleep_ns(10000000);
    REQUIRE(read(fd, &current, sizeof current) == sizeof current);
    REQUIRE(current.old == 1);
    current.old = 0;
    REQUIRE(memcmp(&accepted, &current, sizeof current) == 0);
    *last_stamp = current.updated_ns;
    puts("T3 records, invalid writes and expiry PASS");
    return 0;
}

static int check_cycle(int fd, uint64_t previous)
{
    static const avas_vehicle_signals expected[] = {
        { .gear = AVAS_PARK },
        { .speed_milli_kmh = 12250, .gear = AVAS_DRIVE, .pedal_permille = 400, .ready = 1 },
        { .speed_milli_kmh = 3250, .gear = AVAS_REVERSE, .pedal_permille = 150, .ready = 1 }
    };
    size_t next = 0;
    const uint64_t deadline = now_ns() + 3000000000u;
    while (next < sizeof expected / sizeof expected[0] && now_ns() < deadline) {
        avas_vehicle_signals current;
        REQUIRE(read(fd, &current, sizeof current) == sizeof current);
        if (current.updated_ns > previous) {
            const avas_vehicle_signals *want = &expected[next++];
            REQUIRE(current.old == 0);
            REQUIRE(at(&current, want->speed_milli_kmh, want->gear,
                       want->pedal_permille, want->ready));
            previous = current.updated_ns;
        }
        sleep_ns(10000000);
    }
    REQUIRE(next == sizeof expected / sizeof expected[0]);
    return 0;
}

int main(void)
{
    const int fd = open(AVAS_VEHICLE_PATH, O_RDONLY);
    REQUIRE(fd >= 0);
    const int writer = open(AVAS_VEHICLE_PATH, O_WRONLY);
    REQUIRE(writer >= 0);
    uint64_t last_stamp;
    if (check_device(fd, writer, &last_stamp)) return 1;
    close(writer);
    const pid_t cycle = fork();
    REQUIRE(cycle >= 0);
    if (cycle == 0) {
        close(fd);
        execl("./avas-vehicle", "avas-vehicle", "--replay", "smoke.txt", (char *)NULL);
        _exit(127);
    }
    const int cycle_result = check_cycle(fd, last_stamp);
    int status;
    REQUIRE(waitpid(cycle, &status, 0) == cycle);
    REQUIRE(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    if (cycle_result) return cycle_result;
    puts("T3 cycle reader saw all three samples in order");
    return 0;
}
