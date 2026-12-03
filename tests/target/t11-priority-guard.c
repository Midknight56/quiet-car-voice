#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <time.h>
#include <unistd.h>
#include "../../src/engine/sink.h"

static int stamps;
static int (*write_block)(avas_sink *, const int16_t *);
static int (*close_output)(avas_sink *);

static int capture_block(avas_sink *sink, const int16_t *block)
{
    if (write_block(sink, block) == -1) return -1;
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) == -1) return -1;
    uint64_t stamp = (uint64_t)now.tv_sec * UINT64_C(1000000000) + now.tv_nsec;
    if (write(stamps, &stamp, sizeof stamp) == sizeof stamp) return 0;
    return -1;
}

static int close_capture(avas_sink *sink)
{
    int result = close(stamps);
    return close_output(sink) == -1 ? -1 : result;
}

avas_sink *__real_avas_sink_open_output(const char *output);

avas_sink *__wrap_avas_sink_open_output(const char *output)
{
    avas_sink *sink = __real_avas_sink_open_output(output);
    if (!sink) return NULL;
    stamps = open("t11-backup.stamps", O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (stamps == -1) {
        int error = errno;
        sink->close(sink);
        errno = error;
        return NULL;
    }
    write_block = sink->write;
    close_output = sink->close;
    sink->write = capture_block;
    sink->close = close_capture;
    return sink;
}

#ifdef T11_NORMAL_PRIORITY
int __real_sched_setscheduler(pid_t pid, int policy, const struct sched_param *param);

int __wrap_sched_setscheduler(pid_t pid, int policy, const struct sched_param *param)
{
    (void)policy;
    struct sched_param normal = *param;
    normal.sched_priority = 10;
    return __real_sched_setscheduler(pid, SCHED_RR, &normal);
}
#endif
