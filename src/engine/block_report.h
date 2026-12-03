#ifndef AVAS_BLOCK_REPORT_H
#define AVAS_BLOCK_REPORT_H

#include <inttypes.h>
#include <stdio.h>
#include "session.h"

struct avas_late_block {
    uint32_t block;
    unsigned cpu;
    uint64_t wake_late_ns, finish_late_ns;
};

static inline struct avas_late_block avas_block_record(uint32_t block, unsigned cpu,
                                                       uint64_t woke, uint64_t wake_due,
                                                       uint64_t completed, uint64_t deadline)
{
    return (struct avas_late_block){ block, cpu, avas_block_lateness(woke, wake_due),
                                   avas_block_lateness(completed, deadline) };
}

static inline int avas_write_late_blocks(FILE *file, const struct avas_late_block *records,
                                         uint32_t count)
{
    for (uint32_t i = 0; i < count; ++i) {
        const struct avas_late_block *record = &records[i];
        if (fprintf(file, "%" PRIu32 " %u %" PRIu64 " %" PRIu64 "\n",
                    record->block, record->cpu, record->wake_late_ns, record->finish_late_ns) < 0)
            return -1;
    }
    return 0;
}

#endif
