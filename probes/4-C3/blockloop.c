#define _POSIX_C_SOURCE 200809L
#define _QNX_SOURCE

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <sched.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#ifdef BLOCKLOOP_PULSE
#include <signal.h>
#include <sys/neutrino.h>
#endif

enum {
    sample_rate = 48000,
    max_frames = 512,
    ns_per_second = 1000000000,
    bucket_count = 6
};

static const double turn = 6.283185307179586;

static uint64_t positive_number(const char *input)
{
    if (input[0] < '0' || input[0] > '9') {
        return 0;
    }
    errno = 0;
    char *end;
    uint64_t value = strtoull(input, &end, 10);
    return errno == 0 && *end == '\0' ? value : 0;
}

static void add_ns(struct timespec *time, long ns)
{
    time->tv_nsec += ns;
    if (time->tv_nsec >= ns_per_second) {
        time->tv_nsec -= ns_per_second;
        ++time->tv_sec;
    }
}

#ifdef BLOCKLOOP_PULSE
static int start_pulse(struct timespec deadline, long period_ns, int priority,
                       timer_t *timer)
{
    int channel = ChannelCreate(_NTO_CHF_FIXED_PRIORITY);
    if (channel == -1) {
        return -1;
    }
    int connection = ConnectAttach(0, 0, channel, _NTO_SIDE_CHANNEL, 0);
    if (connection == -1) {
        return -1;
    }
    struct sigevent event;
    SIGEV_PULSE_INIT(&event, connection, priority, _PULSE_CODE_MINAVAIL, 0);
    if (timer_create(CLOCK_MONOTONIC, &event, timer) == -1) {
        return -1;
    }
    add_ns(&deadline, period_ns);
    const struct itimerspec schedule = {
        .it_value = deadline,
        .it_interval = {.tv_sec = 0, .tv_nsec = period_ns}
    };
    return timer_settime(*timer, TIMER_ABSTIME, &schedule, NULL) == 0 ? channel : -1;
}

static int wait_pulse(int channel)
{
    struct _pulse pulse;
    int result;
    do {
        result = MsgReceivePulse(channel, &pulse, sizeof(pulse), NULL);
    } while (result == -1 && errno == EINTR);
    if (result == 0 && pulse.code != _PULSE_CODE_MINAVAIL) {
        errno = EINVAL;
        return -1;
    }
    return result;
}
#endif

static void render(volatile int16_t *samples, int frames, double *phase,
                   uint64_t block)
{
    double speed = 20.0 + 60.0 * (double)(block % 2000) / 1999.0;
    double left_step = turn * (90.0 + 3.0 * speed) / sample_rate;
    double right_step = turn * (130.0 + 4.0 * speed) / sample_rate;

    for (int frame = 0; frame < frames; ++frame) {
        samples[frame * 2] = (int16_t)(12000.0 * sin(phase[0]));
        samples[frame * 2 + 1] = (int16_t)(12000.0 * sin(phase[1]));
        phase[0] += left_step;
        phase[1] += right_step;
        if (phase[0] >= turn) {
            phase[0] -= turn;
        }
        if (phase[1] >= turn) {
            phase[1] -= turn;
        }
    }
}

static int usage(void)
{
    fputs("usage: blockloop [-n blocks] [-b 256|512] [-p priority]\n", stderr);
    return EXIT_FAILURE;
}

int main(int argc, char **argv)
{
    uint64_t blocks = 1000000;
    int frames = 256;
    int priority = 60;
    int option;
    while ((option = getopt(argc, argv, "n:b:p:")) != -1) {
        if (option == '?') {
            return usage();
        }
        uint64_t value = positive_number(optarg);
        switch (option) {
        case 'n':
            if (value == 0) {
                return usage();
            }
            blocks = value;
            break;
        case 'b':
            if (value != 256 && value != 512) {
                return usage();
            }
            frames = (int)value;
            break;
        case 'p':
            if (value == 0 || value > INT_MAX) {
                return usage();
            }
            priority = (int)value;
            break;
        }
    }
    if (optind != argc || priority < sched_get_priority_min(SCHED_FIFO) ||
        priority > sched_get_priority_max(SCHED_FIFO)) {
        return usage();
    }

    volatile int16_t samples[max_frames * 2];
    double phase[2] = {0.0, 0.0};
    render(samples, frames, phase, 0);
    phase[0] = 0.0;
    phase[1] = 0.0;

    if (mlockall(MCL_CURRENT | MCL_FUTURE) == -1) {
        perror("mlockall");
        return EXIT_FAILURE;
    }

    struct sched_param scheduling = {.sched_priority = priority};
    if (sched_setscheduler(0, SCHED_FIFO, &scheduling) == -1 ||
        sched_getparam(0, &scheduling) == -1) {
        perror("scheduler");
        return EXIT_FAILURE;
    }
    if (sched_getscheduler(0) != SCHED_FIFO || scheduling.sched_priority != priority) {
        fputs("requested FIFO priority was not applied\n", stderr);
        return EXIT_FAILURE;
    }

    const int64_t numerator = (int64_t)frames * ns_per_second;
    const long period_ns = (long)(numerator / sample_rate);
    const long remainder = (long)(numerator % sample_rate);
    const int64_t limits[bucket_count - 1] = {
        50000, 250000, 1000000, period_ns, (2 * numerator) / sample_rate
    };
    uint64_t bins[bucket_count] = {0};
    uint64_t late = 0;
    uint64_t worst_ns = 0;
    long carry = 0;
    int checksum = 0;
    struct timespec deadline;

    if (clock_gettime(CLOCK_MONOTONIC, &deadline) == -1) {
        perror("clock_gettime");
        return EXIT_FAILURE;
    }
#ifdef BLOCKLOOP_PULSE
    timer_t timer;
    int channel = start_pulse(deadline, period_ns, priority, &timer);
    if (channel == -1) {
        perror("start pulse timer");
        return EXIT_FAILURE;
    }
#endif
    for (uint64_t block = 0; block < blocks; ++block) {
        carry += remainder;
        add_ns(&deadline, period_ns + carry / sample_rate);
        carry %= sample_rate;

#ifdef BLOCKLOOP_PULSE
        if (wait_pulse(channel) == -1) {
            perror("wait for pulse");
            return EXIT_FAILURE;
        }
#else
        int sleep_status;
        do {
            sleep_status = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &deadline, NULL);
        } while (sleep_status == EINTR);
        if (sleep_status != 0) {
            errno = sleep_status;
            perror("clock_nanosleep");
            return EXIT_FAILURE;
        }
#endif

        struct timespec wake;
        if (clock_gettime(CLOCK_MONOTONIC, &wake) == -1) {
            perror("clock_gettime");
            return EXIT_FAILURE;
        }
        int64_t delta = ((int64_t)wake.tv_sec - deadline.tv_sec) * ns_per_second
                      + wake.tv_nsec - deadline.tv_nsec;
        if (delta > period_ns) {
            ++late;
        }
        if (delta > 0 && (uint64_t)delta > worst_ns) {
            worst_ns = (uint64_t)delta;
        }
        int bucket = 0;
        while (bucket < bucket_count - 1 && delta > limits[bucket]) {
            ++bucket;
        }
        ++bins[bucket];

        render(samples, frames, phase, block);
        checksum ^= samples[2 * frames - 1];
    }

#ifdef BLOCKLOOP_PULSE
    if (timer_delete(timer) == -1) {
        perror("delete pulse timer");
        return EXIT_FAILURE;
    }
    printf("PULSE interval_ns=%ld\n", period_ns);
#endif
    printf("RESULT blocks=%" PRIu64 " late=%" PRIu64 " worst_us=%" PRIu64
           " block_size=%d fifo_priority=%d locked=yes checksum=%d\n",
           blocks, late, (worst_ns + 999) / 1000, frames, priority, checksum);
    printf("HIST le50_us=%" PRIu64 " le250_us=%" PRIu64 " le1000_us=%" PRIu64
           " le_period=%" PRIu64 " le_2period=%" PRIu64 " gt_2period=%" PRIu64 "\n",
           bins[0], bins[1], bins[2], bins[3], bins[4], bins[5]);
    return EXIT_SUCCESS;
}
