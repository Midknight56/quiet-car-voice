#ifndef AVAS_SINK_H
#define AVAS_SINK_H
#include "dsp.h"

/* 4-E owns both backends. Open returns NULL with errno on failure.
 * write takes exactly one block and returns 0 or -1 with errno.
 * close releases the sink even on a flush error, returning 0 or -1.
 * Each stream owns its own handle. Only file output is available in S0. */
typedef struct avas_sink avas_sink;
struct avas_sink {
    int (*write)(avas_sink *sink, const int16_t block[AVAS_BLOCK_SAMPLES]);
    int (*close)(avas_sink *sink);
};
avas_sink *avas_file_sink_open(const char *path);
avas_sink *avas_sound_sink_open(const char *device);
#endif
