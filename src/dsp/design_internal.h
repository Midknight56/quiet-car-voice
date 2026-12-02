#ifndef AVAS_DESIGN_INTERNAL_H
#define AVAS_DESIGN_INTERNAL_H

#include "dsp.h"

int avas_rule_error(char *why, size_t capacity, const char *format, ...);
int avas_valid_layer(const avas_layer *layer);
const char *avas_invalid_profile(const avas_profile *profile);

#endif
