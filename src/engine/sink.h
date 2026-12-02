#ifndef AVAS_SINK_H
#define AVAS_SINK_H
#include "dsp.h"

/* Open returns NULL with errno on failure. Each stream owns its handle.
 * File output is signed 16 bit little endian stereo with no header.
 * write takes one block and returns 0 on acceptance or -1 with errno.
 * close releases the sink and returns 0 or -1 with errno.
 * Sound write queues a copy for a separate writer and returns EAGAIN when full.
 * One producer may write, then close drains the queue and joins the writer. */
typedef struct avas_sink avas_sink;
struct avas_sink {
    int (*write)(avas_sink *sink, const int16_t block[AVAS_BLOCK_SAMPLES]);
    int (*close)(avas_sink *sink);
};
avas_sink *avas_file_sink_open(const char *path);
avas_sink *avas_sound_sink_open(const char *device);
avas_sink *avas_sink_open_output(const char *output);
#endif
