#define _QNX_SOURCE 1
#include <errno.h>
#include <inttypes.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
    if (_syspage_ptr->num_cpu != 4) return 2;
    if (argc == 2 && !strcmp(argv[1], "--shape")) return 0;
    if (argc != 3 || (strcmp(argv[2], "8") && strcmp(argv[2], "1"))) return 2;
    char *end;
    long id = strtol(argv[1], &end, 10);
    pid_t pid = (pid_t)id;
    struct sched_param policy;
    if (*end || id <= 0 || pid != id || sched_getparam(pid, &policy) || policy.sched_priority != atoi(argv[2])) {
        fprintf(stderr, "T8 RED: model main thread did not read back at priority %s\n", argv[2]);
        return 1;
    }
    if (stamp(CLOCK_MONOTONIC)) return 1;
    clockid_t clock;
    int status = clock_getcpuclockid(pid, &clock);
    if (status) { errno = status; perror("model worker clock"); return 1; }
    if (stamp(clock)) { perror("read model worker clock"); return 1; }
    return 0;
}
