#include <inttypes.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    char *end;
    long pid = strtol(argv[1], &end, 10);
    if (end == argv[1] || *end || pid <= 1 || pid > INT_MAX) return 2;

    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) == -1 || kill((pid_t)pid, SIGKILL) == -1) {
        perror("stop engine");
        return 1;
    }
    printf("%" PRIu64 "\n", (uint64_t)now.tv_sec * UINT64_C(1000000000) + (uint64_t)now.tv_nsec);
    return 0;
}
