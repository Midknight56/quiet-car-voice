#define _QNX_SOURCE
#include <alsa/asoundlib.h>
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

enum { RATE = 48000, CHANNELS = 2, BLOCK = 256, SECONDS = 6, FREQUENCY = 440 };

static int configure(snd_pcm_t *pcm)
{
    snd_pcm_hw_params_t *hw;
    snd_pcm_uframes_t period = 960;
    snd_pcm_uframes_t buffer = period * 4;
    int rc = snd_pcm_hw_params_malloc(&hw);
    if (rc < 0)
        return rc;

    rc = snd_pcm_hw_params_any(pcm, hw);
    if (rc >= 0)
        rc = snd_pcm_hw_params_set_access(pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED);
    if (rc >= 0)
        rc = snd_pcm_hw_params_set_format(pcm, hw, SND_PCM_FORMAT_S32_LE);
    if (rc >= 0)
        rc = snd_pcm_hw_params_set_channels(pcm, hw, CHANNELS);
    if (rc >= 0)
        rc = snd_pcm_hw_params_set_rate(pcm, hw, RATE, 0);
    if (rc >= 0)
        rc = snd_pcm_hw_params_set_period_size_near(pcm, hw, &period, NULL);
    if (rc >= 0)
        rc = snd_pcm_hw_params_set_buffer_size_near(pcm, hw, &buffer);
    if (rc >= 0)
        rc = snd_pcm_hw_params(pcm, hw);
    if (rc >= 0)
        rc = snd_pcm_get_params(pcm, &buffer, &period);
    snd_pcm_hw_params_free(hw);
    if (rc >= 0) {
        printf("Stream period: %lu frames, buffer: %lu frames\n",
               (unsigned long)period, (unsigned long)buffer);
        fflush(stdout);
    }
    return rc;
}

static int64_t monotonic_ns(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return -1;
    return (int64_t)ts.tv_sec * INT64_C(1000000000) + ts.tv_nsec;
}

static int play(snd_pcm_t *pcm)
{
    const int frames = RATE * SECONDS;
    const int64_t block_ns = INT64_C(1000000000) * BLOCK / RATE;
    int32_t samples[BLOCK * CHANNELS];
    int calls = 0;
    int over = 0;
    int64_t total = 0;
    int64_t longest = 0;
    const double phase_step = 6.283185307179586 * FREQUENCY / RATE;

    for (int offset = 0; offset < frames; offset += BLOCK) {
        for (int i = 0; i < BLOCK; ++i) {
            double level = 0.365 * sin(phase_step * (offset + i));
            samples[2 * i] = (int32_t)(level * INT32_MAX);
            samples[2 * i + 1] = samples[2 * i];
        }
        for (snd_pcm_sframes_t done = 0; done < BLOCK;) {
            const int64_t start = monotonic_ns();
            if (start < 0)
                return -errno;
            const snd_pcm_sframes_t written = snd_pcm_writei(pcm, samples + done * CHANNELS, BLOCK - done);
            const int64_t end = monotonic_ns();
            if (end < 0)
                return -errno;
            if (written <= 0)
                return written < 0 ? (int)written : -EIO;
            const int64_t elapsed = end - start;
            ++calls;
            total += elapsed;
            if (elapsed > longest)
                longest = elapsed;
            if (elapsed > block_ns)
                ++over;
            done += written;
        }
    }
    printf("Played %d Hz: %d frames, %d blocks\n", FREQUENCY, frames, frames / BLOCK);
    printf("Write calls: %d, mean %.3f ms, max %.3f ms, over 5.333 ms: %d\n",
           calls, total / (calls * 1e6), longest / 1e6, over);
    fflush(stdout);
    return snd_pcm_drain(pcm);
}

int main(void)
{
    snd_pcm_t *pcm;
    const char *step = "open";
    int rc = snd_pcm_open(&pcm, "hw:0,0", SND_PCM_STREAM_PLAYBACK, 0);
    if (rc >= 0) {
        step = "configure";
        rc = configure(pcm);
        if (rc >= 0) {
            step = "write or drain";
            rc = play(pcm);
        }
        const int close_rc = snd_pcm_close(pcm);
        if (rc >= 0) {
            step = "close";
            rc = close_rc;
        }
    }
    if (rc < 0)
        fprintf(stderr, "%s: %s (%d)\n", step, snd_strerror(rc), rc);
    return rc < 0;
}
