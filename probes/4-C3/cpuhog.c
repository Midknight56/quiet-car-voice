#define _POSIX_C_SOURCE 200809L
#define _QNX_SOURCE

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static void *spin(void *unused)
{
    (void)unused;
    volatile uint32_t value = 1;
    for (;;) {
        value = value * 1664525u + 1013904223u;
    }
    return NULL;
}

int main(int argc, char **argv)
{
    if (argc != 2 || argv[1][0] < '1' || argv[1][0] > '9') {
        fputs("usage: cpuhog threads\n", stderr);
        return EXIT_FAILURE;
    }
    errno = 0;
    char *end;
    long threads = strtol(argv[1], &end, 10);
    if (errno != 0 || *end != '\0' || threads > 1024) {
        fputs("usage: cpuhog threads\n", stderr);
        return EXIT_FAILURE;
    }

    struct sched_param scheduling;
    int policy;
    if (pthread_getschedparam(pthread_self(), &policy, &scheduling) != 0) {
        fputs("could not read hog priority\n", stderr);
        return EXIT_FAILURE;
    }
    for (long i = 0; i < threads; ++i) {
        pthread_t thread;
        int status = pthread_create(&thread, NULL, spin, NULL);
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
