#define _POSIX_C_SOURCE 200809L
#define _QNX_SOURCE

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

struct duty_cycle {
    uint64_t busy_ns;
    uint64_t period_ns;
};

static uint64_t now_ns(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) == -1) {
        perror("read load clock");
        exit(EXIT_FAILURE);
    }
    return (uint64_t)now.tv_sec * 1000000000 + now.tv_nsec;
}

static void sleep_until(uint64_t ns)
{
    const struct timespec until = { .tv_sec = ns / 1000000000, .tv_nsec = ns % 1000000000 };
    int status;
    do status = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL); while (status == EINTR);
    if (status != 0) {
        errno = status;
        perror("wait for next load period");
        exit(EXIT_FAILURE);
    }
}

static void *spin(void *options)
{
    const struct duty_cycle *cycle = options;
    volatile uint32_t value = 1;
    if (cycle->period_ns == 0) {
        for (;;) value = value * 1664525u + 1013904223u;
    }
    for (;;) {
        uint64_t now = now_ns();
        uint64_t start = now - now % cycle->period_ns;
        uint64_t end = start + cycle->busy_ns;
        while (now < end) {
            for (int i = 0; i < 128; ++i) value = value * 1664525u + 1013904223u;
            now = now_ns();
        }
        sleep_until(start + cycle->period_ns);
    }
    return NULL;
}

static long positive_number(const char *text, long max)
{
    if (*text < '1' || *text > '9') return 0;
    errno = 0;
    char *end;
    long number = strtol(text, &end, 10);
    return errno || *end || number > max ? 0 : number;
}

int main(int argc, char **argv)
{
    long threads = argc > 1 ? positive_number(argv[1], 1024) : 0;
    long busy_ms = argc == 4 ? positive_number(argv[2], 1000) : 0;
    long idle_ms = argc == 4 ? positive_number(argv[3], 1000) : 0;
    if (!threads || (argc != 2 && (argc != 4 || !busy_ms || !idle_ms))) {
        fputs("usage: cpuhog threads [busy_ms idle_ms]\n", stderr);
        return EXIT_FAILURE;
    }
    struct duty_cycle cycle = { .busy_ns = busy_ms * 1000000, .period_ns = (busy_ms + idle_ms) * 1000000 };

    struct sched_param scheduling;
    int policy;
    if (pthread_getschedparam(pthread_self(), &policy, &scheduling) != 0) {
        fputs("could not read hog priority\n", stderr);
        return EXIT_FAILURE;
    }
    for (long i = 0; i < threads; ++i) {
        pthread_t thread;
        int status = pthread_create(&thread, NULL, spin, &cycle);
        if (status != 0) {
            errno = status;
            perror("pthread_create");
            return EXIT_FAILURE;
        }
    }
    printf("HOG threads=%ld priority=%d pid=%ld\n",
           threads, scheduling.sched_priority, (long)getpid());
    fflush(stdout);
    for (;;) {
        pause();
    }
}
