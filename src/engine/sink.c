#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include "sink.h"

struct file_sink { avas_sink ops; FILE *stream; };

static int file_write(avas_sink *sink, const int16_t block[AVAS_BLOCK_SAMPLES])
{
    struct file_sink *file = (struct file_sink *)sink;
    return fwrite(block, sizeof *block, AVAS_BLOCK_SAMPLES, file->stream) == AVAS_BLOCK_SAMPLES ? 0 : -1;
}

static int file_close(avas_sink *sink)
{
    struct file_sink *file = (struct file_sink *)sink;
    int rc = fclose(file->stream);
    free(file);
    return rc;
}

avas_sink *avas_file_sink_open(const char *path)
{
    struct file_sink *file = malloc(sizeof *file);
    if (!file) return NULL;
    file->stream = fopen(path, "wb");
    if (!file->stream) {
        free(file);
        return NULL;
    }
    file->ops = (avas_sink){file_write, file_close};
    return &file->ops;
}

avas_sink *avas_sound_sink_open(const char *device)
{
    (void)device;
    errno = ENOSYS;
    return NULL;
}
