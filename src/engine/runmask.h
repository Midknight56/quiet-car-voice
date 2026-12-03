#ifndef AVAS_RUNMASK_H
#define AVAS_RUNMASK_H

#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>

static inline int avas_set_runmask(const char *text, int (*set_mask)(uint64_t))
{
    if (!text) return 0;
    if (*text >= '0' && *text <= '9') {
        const int base = text[0] == '0' && (text[1] == 'x' || text[1] == 'X') ? 16 : 10;
        char *end;
        errno = 0;
        const uintmax_t mask = strtoumax(text, &end, base);
        if (!errno && !*end && mask != 0 && mask <= UINT64_MAX)
            return set_mask((uint64_t)mask);
    }
    errno = EINVAL;
    return -1;
}

#ifdef __QNXNTO__
#include <sys/neutrino.h>

static inline int avas_apply_runmask(uint64_t mask)
{
    return ThreadCtl(_NTO_TCTL_RUNMASK, (void *)(uintptr_t)mask);
}
#endif

#endif
