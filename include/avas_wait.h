#ifndef AVAS_WAIT_H
#define AVAS_WAIT_H
/* A service may still be starting when a client runs (a busy machine shows this).
 * Clients wait for it with a deadline instead of opening once and failing. */
#include <errno.h>
#include <fcntl.h>
#include <time.h>

#define AVAS_WAIT_MS 8000
#define AVAS_WAIT_STEP_MS 50

static inline void avas_wait_step(void)
{
    struct timespec step = { 0, AVAS_WAIT_STEP_MS * 1000000L };
    while (nanosleep(&step, &step) == -1 && errno == EINTR) {}
}

/* Opens path, retrying while it does not exist yet. Returns the descriptor or -1 with errno. */
static inline int avas_wait_open(const char *path, int flags, unsigned timeout_ms)
{
    for (unsigned waited = 0;; waited += AVAS_WAIT_STEP_MS) {
        int fd = open(path, flags);
        if (fd != -1 || errno != ENOENT || waited >= timeout_ms) return fd;
        avas_wait_step();
    }
}

#ifdef __QNXNTO__
#include <sys/dispatch.h>
/* Opens a named channel, retrying while the server has not attached its name yet. */
static inline int avas_wait_name_open(const char *name, unsigned timeout_ms)
{
    for (unsigned waited = 0;; waited += AVAS_WAIT_STEP_MS) {
        int coid = name_open(name, 0);
        if (coid != -1 || errno != ENOENT || waited >= timeout_ms) return coid;
        avas_wait_step();
    }
}
#endif
#endif
