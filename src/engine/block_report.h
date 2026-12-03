#ifndef AVAS_BLOCK_REPORT_H
#define AVAS_BLOCK_REPORT_H

#include <inttypes.h>
#include <stdio.h>
#include "session.h"

struct avas_late_block {
    uint32_t block;
    unsigned cpu;
    uint64_t finish_late_ns;
};

static inline int avas_write_late_blocks(FILE *file, const struct avas_late_block *records,
                                         uint32_t count)
{
    for (uint32_t i = 0; i < count; ++i) {
        const struct avas_late_block *record = &records[i];
        if (fprintf(file, "%" PRIu32 " %u %" PRIu64 "\n",
                    record->block, record->cpu, record->finish_late_ns) < 0)
            return -1;
    }
    return 0;
}

#endif
