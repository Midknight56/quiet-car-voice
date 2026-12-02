#define _QNX_SOURCE 1
#include <errno.h>
#include <inttypes.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <sys/syspage.h>

static int stamp(clockid_t clock)
{
    struct timespec value;
    if (clock_gettime(clock, &value) != 0) return 1;
    printf("%" PRIu64 "\n", (uint64_t)value.tv_sec * UINT64_C(1000000000) + value.tv_nsec);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2 || _syspage_ptr->num_cpu != 4) return 2;
    pid_t pid = (pid_t)strtol(argv[1], NULL, 10);
    struct sched_param policy;
    if (pid <= 0 || sched_getparam(pid, &policy) || policy.sched_priority != 8) {
        fputs("T8 RED: model worker did not read back at priority 8\n", stderr);
        return 1;
    }
    if (stamp(CLOCK_MONOTONIC)) return 1;
    clockid_t clock;
    int status = clock_getcpuclockid(pid, &clock);
    if (status) { errno = status; perror("model worker clock"); return 1; }
    if (stamp(clock)) { perror("read model worker clock"); return 1; }
    return 0;
}
