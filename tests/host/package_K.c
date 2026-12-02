#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <semaphore.h>
#include <string.h>
#include "sink.h"
#include "test.h"

static struct fake_device {
    sem_t started, release;
    int attempts, underruns, finished;
    size_t samples;
    int16_t received[AVAS_BLOCK_SAMPLES * 9];
} fake;

int avas_pcm_open(const char *device, void **context)
{
    if (strcmp(device, "fake")) return -ENOENT;
    *context = &fake;
    return 0;
}

int avas_pcm_write(void *context, const int16_t *samples, unsigned frames)
{
    struct fake_device *device = context;
    if (++device->attempts == 1) {
        sem_post(&device->started);
        while (sem_wait(&device->release) == -1 && errno == EINTR) {}
        return -EPIPE;
    }
    if (frames > 61) frames = 61;
    const size_t count = frames * AVAS_CHANNELS;
    if (device->samples + count > sizeof device->received / sizeof *samples) return -EIO;
    memcpy(device->received + device->samples, samples, count * sizeof *samples);
    device->samples += count;
    return (int)frames;
}

int avas_pcm_prepare(void *context)
{
    struct fake_device *device = context;
    ++device->underruns;
    return 0;
}

int avas_pcm_finish(void *context, int drain)
{
    struct fake_device *device = context;
    device->finished = drain;
    return 0;
}

int package_K(void)
{
    CHECK(sem_init(&fake.started, 0, 0) == 0);
    CHECK(sem_init(&fake.release, 0, 0) == 0);
    avas_sink *sink = avas_sink_open_output("pcm:fake");
    CHECK(sink != NULL);

    int16_t block[AVAS_BLOCK_SAMPLES];
    int accepted = 0, full = 0;
    for (int id = 1; id <= 10; ++id) {
        for (size_t i = 0; i < AVAS_BLOCK_SAMPLES; ++i)
            block[i] = (int16_t)(id * AVAS_BLOCK_SAMPLES + i);
        if (sink->write(sink, block) == -1) {
            full = errno == EAGAIN;
            break;
        }
        ++accepted;
        if (id == 1) {
            while (sem_wait(&fake.started) == -1 && errno == EINTR) {}
        }
    }
    /* The producer reached the full queue while the first device write was held. */
    memset(block, 0, sizeof block);
    CHECK(sem_post(&fake.release) == 0);
    CHECK(sink->close(sink) == 0);
    CHECK(full && accepted >= 4 && accepted <= 9);
    CHECK(fake.underruns == 1 && fake.finished == 1);
    CHECK(fake.samples == (size_t)accepted * AVAS_BLOCK_SAMPLES);
    for (size_t i = 0; i < fake.samples; ++i)
        CHECK(fake.received[i] == (int16_t)(AVAS_BLOCK_SAMPLES + i));
    CHECK(sem_destroy(&fake.started) == 0);
    CHECK(sem_destroy(&fake.release) == 0);
    puts("4 K queue order, full queue, short writes, underrun recovery and drain");
    return 0;
}
