#include <string.h>
#include "dsp.h"

void avas_silence(int16_t output[AVAS_BLOCK_SAMPLES])
{
    memset(output, 0, AVAS_BLOCK_SAMPLES * sizeof *output);
}
