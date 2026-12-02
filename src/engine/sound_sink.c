#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sink.h"

#ifdef __QNXNTO__
#include <alsa/asoundlib.h>

static int avas_pcm_open(const char *device, void **context)
{
    snd_pcm_t *pcm;
    int rc = snd_pcm_open(&pcm, device, SND_PCM_STREAM_PLAYBACK, 0);
    if (rc < 0) return rc;

    snd_pcm_hw_params_t *params;
    rc = snd_pcm_hw_params_malloc(&params);
    if (rc >= 0) {
        snd_pcm_uframes_t period = 768, buffer = period * 4;
        rc = snd_pcm_hw_params_any(pcm, params);
        if (rc >= 0) rc = snd_pcm_hw_params_set_access(pcm, params, SND_PCM_ACCESS_RW_INTERLEAVED);
        if (rc >= 0) rc = snd_pcm_hw_params_set_format(pcm, params, SND_PCM_FORMAT_S16_LE);
        if (rc >= 0) rc = snd_pcm_hw_params_set_channels(pcm, params, AVAS_CHANNELS);
        if (rc >= 0) rc = snd_pcm_hw_params_set_rate(pcm, params, AVAS_RATE, 0);
        if (rc >= 0) rc = snd_pcm_hw_params_set_period_size_near(pcm, params, &period, NULL);
        if (rc >= 0) rc = snd_pcm_hw_params_set_buffer_size_near(pcm, params, &buffer);
        if (rc >= 0) rc = snd_pcm_hw_params(pcm, params);
        snd_pcm_hw_params_free(params);
    }
    if (rc < 0) {
        snd_pcm_close(pcm);
        return rc;
    }
    *context = pcm;
    return 0;
}

static int avas_pcm_write(void *context, const int16_t *samples, unsigned frames)
{
    return (int)snd_pcm_writei(context, samples, frames);
}

static int avas_pcm_prepare(void *context)
{
    return snd_pcm_prepare(context);
}

static int avas_pcm_finish(void *context, int drain)
{
    int rc = drain ? snd_pcm_drain(context) : 0;
    int closed = snd_pcm_close(context);
    return rc < 0 ? rc : closed;
}
#else
/* The host test supplies a device that can hold a write open. */
int avas_pcm_open(const char *device, void **context);
int avas_pcm_write(void *context, const int16_t *samples, unsigned frames);
int avas_pcm_prepare(void *context);
int avas_pcm_finish(void *context, int drain);
#endif

enum { QUEUE_BLOCKS = 8 };
_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "sound queue indices must be lock free");

struct sound_sink {
    avas_sink ops;
    void *device;
    pthread_t writer;
    sem_t ready;
    /* The producer advances head. The writer releases each slot by advancing tail. */
    atomic_uint head, tail, overruns;
    atomic_int closing, error;
    unsigned underruns;
    int16_t blocks[QUEUE_BLOCKS][AVAS_BLOCK_SAMPLES];
};

static void report_counts(const struct sound_sink *sound)
{
    fprintf(stderr, "sound sink overruns=%u underruns=%u\n",
            atomic_load_explicit(&sound->overruns, memory_order_relaxed), sound->underruns);
}

static int write_device(struct sound_sink *sound, const int16_t *block)
{
    unsigned done = 0;
    int prepared = 0;
    while (done < AVAS_FRAMES) {
        int rc = avas_pcm_write(sound->device, block + done * AVAS_CHANNELS, AVAS_FRAMES - done);
        if (rc == -EINTR) continue;
        if (rc == -EPIPE) {
            ++sound->underruns;
            report_counts(sound);
            if (prepared) return EPIPE;
            rc = avas_pcm_prepare(sound->device);
            if (rc < 0) return -rc;
            prepared = 1;
            continue;
        }
        if (rc <= 0) return rc < 0 ? -rc : EIO;
        done += (unsigned)rc;
        prepared = 0;
    }
    return 0;
}

static void *write_queue(void *arg)
{
    struct sound_sink *sound = arg;
    int error = 0;
    int played = 0;
    unsigned tail = 0;
    for (;;) {
        int rc;
        do rc = sem_wait(&sound->ready); while (rc == -1 && errno == EINTR);
        if (rc == -1) { error = errno; break; }

        const int closing = atomic_load_explicit(&sound->closing, memory_order_acquire);
        const unsigned head = atomic_load_explicit(&sound->head, memory_order_acquire);
        if (tail == head && closing) break;
        error = write_device(sound, sound->blocks[tail % QUEUE_BLOCKS]);
        if (error) break;
        played = 1;
        atomic_store_explicit(&sound->tail, ++tail, memory_order_release);
    }
    if (error) atomic_store_explicit(&sound->error, error, memory_order_release);
    const int rc = avas_pcm_finish(sound->device, !error && played);
    if (rc == -EPIPE) ++sound->underruns;
    if (rc < 0 && !error) atomic_store_explicit(&sound->error, -rc, memory_order_release);
    report_counts(sound);
    return NULL;
}

static int sound_write(avas_sink *sink, const int16_t block[AVAS_BLOCK_SAMPLES])
{
    struct sound_sink *sound = (struct sound_sink *)sink;
    const int error = atomic_load_explicit(&sound->error, memory_order_acquire);
    if (error) { errno = error; return -1; }

    const unsigned head = atomic_load_explicit(&sound->head, memory_order_relaxed);
    const unsigned tail = atomic_load_explicit(&sound->tail, memory_order_acquire);
    if (head - tail == QUEUE_BLOCKS) {
        atomic_fetch_add_explicit(&sound->overruns, 1, memory_order_relaxed);
        errno = EAGAIN;
        return -1;
    }
    memcpy(sound->blocks[head % QUEUE_BLOCKS], block, sizeof sound->blocks[0]);
    atomic_store_explicit(&sound->head, head + 1, memory_order_release);
    return sem_post(&sound->ready);
}

static int sound_close(avas_sink *sink)
{
    struct sound_sink *sound = (struct sound_sink *)sink;
    atomic_store_explicit(&sound->closing, 1, memory_order_release);
    if (sem_post(&sound->ready) == -1) return -1;
    int error = pthread_join(sound->writer, NULL);
    if (error) { errno = error; return -1; }
    error = atomic_load_explicit(&sound->error, memory_order_acquire);
    sem_destroy(&sound->ready);
    free(sound);
    if (error) { errno = error; return -1; }
    return 0;
}

avas_sink *avas_sound_sink_open(const char *device)
{
    if (!device || !*device) { errno = EINVAL; return NULL; }
    struct sound_sink *sound = calloc(1, sizeof *sound);
    if (!sound) return NULL;
    int error = -avas_pcm_open(device, &sound->device);
    if (error) goto free_sound;
    if (sem_init(&sound->ready, 0, 0) == -1) {
        error = errno;
        goto release_device;
    }
    atomic_init(&sound->head, 0);
    atomic_init(&sound->tail, 0);
    atomic_init(&sound->overruns, 0);
    atomic_init(&sound->closing, 0);
    atomic_init(&sound->error, 0);
    sound->ops = (avas_sink){sound_write, sound_close};
    error = pthread_create(&sound->writer, NULL, write_queue, sound);
    if (!error) {
        report_counts(sound);
        return &sound->ops;
    }
    sem_destroy(&sound->ready);
release_device:
    avas_pcm_finish(sound->device, 0);
free_sound:
    free(sound);
    errno = error;
    return NULL;
}
