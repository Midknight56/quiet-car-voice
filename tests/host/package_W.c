#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "avas_wait.h"
#include "test.h"

static char late_path[64];

static void *create_late(void *unused)
{
    (void)unused;
    struct timespec delay = { 0, 300 * 1000000L };
    nanosleep(&delay, NULL);
    FILE *file = fopen(late_path, "w");
    if (file) fclose(file);
    return NULL;
}

int package_W(void)
{
    snprintf(late_path, sizeof late_path, "/tmp/avas-wait-%ld", (long)getpid());
    unlink(late_path);

    /* A path that never appears gives ENOENT after the deadline, not at once and not never. */
    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);
    int fd = avas_wait_open(late_path, O_RDONLY, 200);
    clock_gettime(CLOCK_MONOTONIC, &end);
    long ms = (end.tv_sec - start.tv_sec) * 1000 + (end.tv_nsec - start.tv_nsec) / 1000000;
    CHECK(fd == -1 && errno == ENOENT);
    CHECK(ms >= 200 && ms < 1000);

    /* A path that appears while waiting is opened. */
    pthread_t thread;
    CHECK(pthread_create(&thread, NULL, create_late, NULL) == 0);
    fd = avas_wait_open(late_path, O_RDONLY, 2000);
    pthread_join(thread, NULL);
    CHECK(fd != -1);
    close(fd);
    unlink(late_path);
    return 0;
}
