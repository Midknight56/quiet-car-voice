#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "sink.h"

#ifdef __QNXNTO__
#include <alsa/asoundlib.h>

static void avas_pcm_report_settings(snd_pcm_t *pcm)
{
    snd_pcm_sw_params_t *params;
    snd_pcm_uframes_t period, buffer, threshold, avail_min;
    int rc = snd_pcm_get_params(pcm, &buffer, &period);
    if (rc < 0) goto report_error;
    rc = snd_pcm_sw_params_malloc(&params);
    if (rc < 0) goto report_error;
    rc = snd_pcm_sw_params_current(pcm, params);
    if (rc >= 0) rc = snd_pcm_sw_params_get_start_threshold(params, &threshold);
    if (rc >= 0) rc = snd_pcm_sw_params_get_avail_min(params, &avail_min);
    snd_pcm_sw_params_free(params);
    if (rc < 0) goto report_error;
    fprintf(stderr, "sound pcm start_threshold=%ju avail_min=%ju period=%ju buffer=%ju\n",
            (uintmax_t)threshold, (uintmax_t)avail_min, (uintmax_t)period, (uintmax_t)buffer);
    return;

report_error:
    fprintf(stderr, "sound pcm settings_errno=%d\n", -rc);
}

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
    avas_pcm_report_settings(pcm);
    *context = pcm;
    return 0;
}

static void avas_pcm_report_underrun(snd_pcm_t *pcm, const char *operation)
{
    snd_pcm_status_t *status;
    snd_pcm_status_alloca(&status);
    const int rc = snd_pcm_status(pcm, status);
    if (rc < 0) {
        fprintf(stderr, "sound pcm underrun operation=%s status_errno=%d avail=%jd\n",
                operation, -rc, (intmax_t)snd_pcm_avail(pcm));
        return;
    }
    fprintf(stderr, "sound pcm underrun operation=%s avail=%ju delay=%jd\n",
            operation, (uintmax_t)snd_pcm_status_get_avail(status),
            (intmax_t)snd_pcm_status_get_delay(status));
}

static int avas_pcm_write(void *context, const int16_t *samples, unsigned frames)
{
    const int rc = (int)snd_pcm_writei(context, samples, frames);
    if (rc == -EPIPE) avas_pcm_report_underrun(context, "write");
    return rc;
}

static int avas_pcm_prepare(void *context)
{
    return snd_pcm_prepare(context);
}

static int avas_pcm_finish(void *context, int drain)
{
    int rc = drain ? snd_pcm_drain(context) : 0;
    if (rc == -EPIPE) avas_pcm_report_underrun(context, "drain");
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
_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "sound counters must be lock free");

struct block_rate {
    uint64_t first_ns, last_ns;
    unsigned blocks;
};

struct sound_sink {
    avas_sink ops;
    void *device;
    pthread_t writer;
    pthread_mutex_t queue;
    sem_t ready;
    unsigned head, tail, high_depth, drops;
    atomic_uint overruns, written;
    int closing;
    atomic_int error;
    unsigned underruns;
    struct block_rate producer_rate, writer_rate;
    int16_t blocks[QUEUE_BLOCKS][AVAS_BLOCK_SAMPLES];
};

static uint64_t mark_block(struct block_rate *rate)
{
    struct timespec now;
    const uint64_t ns = clock_gettime(CLOCK_MONOTONIC, &now) == 0 ?
        (uint64_t)now.tv_sec * UINT64_C(1000000000) + now.tv_nsec : 0;
    if (rate->blocks++ == 0) rate->first_ns = ns;
    rate->last_ns = ns;
    return ns;
}

static uint64_t span(const struct block_rate *rate)
{
    return rate->first_ns && rate->last_ns >= rate->first_ns ? rate->last_ns - rate->first_ns : 0;
}

static void report_counts(const struct sound_sink *sound)
{
    fprintf(stderr, "sound sink overruns=%u underruns=%u\n",
            atomic_load_explicit(&sound->overruns, memory_order_relaxed), sound->underruns);
}

static void report_summary(const struct sound_sink *sound)
{
    fprintf(stderr, "sound queue overruns=%u underruns=%u drops=%u high_depth=%u "
            "submitted=%u submit_span_ns=%" PRIu64 " written=%u write_span_ns=%" PRIu64 "\n",
            atomic_load_explicit(&sound->overruns, memory_order_relaxed), sound->underruns,
            sound->drops, sound->high_depth, sound->producer_rate.blocks, span(&sound->producer_rate),
            sound->writer_rate.blocks, span(&sound->writer_rate));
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
    int16_t block[AVAS_BLOCK_SAMPLES];
    for (;;) {
        int rc;
        do rc = sem_wait(&sound->ready); while (rc == -1 && errno == EINTR);
        if (rc == -1) { error = errno; break; }

        pthread_mutex_lock(&sound->queue);
        if (sound->tail == sound->head && sound->closing) {
            pthread_mutex_unlock(&sound->queue);
            break;
        }
        memcpy(block, sound->blocks[sound->tail % QUEUE_BLOCKS], sizeof block);
        ++sound->tail;
        pthread_mutex_unlock(&sound->queue);

        error = write_device(sound, block);
        if (error) break;
        mark_block(&sound->writer_rate);
        atomic_store_explicit(&sound->written, sound->writer_rate.blocks, memory_order_relaxed);
    }
    if (error) atomic_store_explicit(&sound->error, error, memory_order_release);
    const int rc = avas_pcm_finish(sound->device, !error && sound->writer_rate.blocks);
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

    const uint64_t submitted_ns = mark_block(&sound->producer_rate);
    pthread_mutex_lock(&sound->queue);
    const unsigned depth = sound->head - sound->tail;
    const int full = depth == QUEUE_BLOCKS;
    if (full) {
        ++sound->tail;
        ++sound->drops;
        atomic_fetch_add_explicit(&sound->overruns, 1, memory_order_relaxed);
    } else if (depth + 1 > sound->high_depth) {
        sound->high_depth = depth + 1;
    }
    memcpy(sound->blocks[sound->head % QUEUE_BLOCKS], block, sizeof sound->blocks[0]);
    ++sound->head;
    pthread_mutex_unlock(&sound->queue);

    if (full) {
        const uint64_t start = sound->producer_rate.first_ns;
        const uint64_t elapsed = start && submitted_ns >= start ? submitted_ns - start : 0;
        fprintf(stderr, "sound overrun elapsed_ns=%" PRIu64 " submitted=%u written=%u drops=%u\n",
                elapsed, sound->producer_rate.blocks,
                atomic_load_explicit(&sound->written, memory_order_relaxed), sound->drops);
        return 0;
    }
    return sem_post(&sound->ready);
}

static int sound_close(avas_sink *sink)
{
    struct sound_sink *sound = (struct sound_sink *)sink;
    pthread_mutex_lock(&sound->queue);
    sound->closing = 1;
    pthread_mutex_unlock(&sound->queue);
    if (sem_post(&sound->ready) == -1) return -1;
    int error = pthread_join(sound->writer, NULL);
    if (error) { errno = error; return -1; }
    error = atomic_load_explicit(&sound->error, memory_order_acquire);
    report_summary(sound);
    sem_destroy(&sound->ready);
    pthread_mutex_destroy(&sound->queue);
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
    pthread_mutexattr_t attr;
    error = pthread_mutexattr_init(&attr);
    if (error) goto release_device;
    error = pthread_mutexattr_setprotocol(&attr, PTHREAD_PRIO_INHERIT);
    if (!error) error = pthread_mutex_init(&sound->queue, &attr);
    pthread_mutexattr_destroy(&attr);
    if (error) goto release_device;
    if (sem_init(&sound->ready, 0, 0) == -1) {
        error = errno;
        goto release_queue;
    }
    atomic_init(&sound->overruns, 0);
    atomic_init(&sound->written, 0);
    atomic_init(&sound->error, 0);
    sound->ops = (avas_sink){sound_write, sound_close};
    error = pthread_create(&sound->writer, NULL, write_queue, sound);
    if (!error) {
        report_counts(sound);
        return &sound->ops;
    }
    sem_destroy(&sound->ready);
release_queue:
    pthread_mutex_destroy(&sound->queue);
release_device:
    avas_pcm_finish(sound->device, 0);
free_sound:
    free(sound);
    errno = error;
    return NULL;
}
