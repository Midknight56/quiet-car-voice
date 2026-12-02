#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "sink.h"

struct file_sink { avas_sink ops; int fd; };

static int file_write(avas_sink *sink, const int16_t block[AVAS_BLOCK_SAMPLES])
{
    struct file_sink *file = (struct file_sink *)sink;
    const unsigned char *data = (const unsigned char *)block;
    size_t remaining = AVAS_BLOCK_SAMPLES * sizeof *block;
    while (remaining > 0) {
        const ssize_t bytes = write(file->fd, data, remaining);
        if (bytes == -1 && errno == EINTR) continue;
        if (bytes == -1) return -1;
        if (bytes == 0) { errno = EIO; return -1; }
        data += bytes;
        remaining -= bytes;
    }
    return 0;
}

static int file_close(avas_sink *sink)
{
    struct file_sink *file = (struct file_sink *)sink;
    int rc = close(file->fd);
    int error = errno;
    free(file);
    if (rc == -1) errno = error;
    return rc;
}

avas_sink *avas_file_sink_open(const char *path)
{
    struct file_sink *file = malloc(sizeof *file);
    if (!file) return NULL;
    file->fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (file->fd == -1) {
        int error = errno;
        free(file);
        errno = error;
        return NULL;
    }
    file->ops = (avas_sink){file_write, file_close};
    return &file->ops;
}

avas_sink *avas_sink_open_output(const char *output)
{
    if (strncmp(output, "pcm:", 4) == 0) return avas_sound_sink_open(output + 4);
    return avas_file_sink_open(output);
}

#ifndef AVAS_ENABLE_SOUND
/* File sink probes link this file without the sound library. */
avas_sink *avas_sound_sink_open(const char *device)
{
    (void)device;
    errno = ENOTSUP;
    return NULL;
}
#endif
