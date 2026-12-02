#ifndef AVAS_DESIGNER_H
#define AVAS_DESIGNER_H

#include <stddef.h>

/* The caller supplies the location of the successful model run. Zero means
 * the checked proposal replaced active_path. A refusal leaves it untouched. */
int avas_designer_apply(const char *source, const char *draft_path, const char *profile_path,
                        const char *active_path, char *why, size_t capacity);

#endif
