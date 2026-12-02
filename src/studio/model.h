#ifndef STUDIO_MODEL_H
#define STUDIO_MODEL_H

#include <stdio.h>
#include "controls.h"

enum { STUDIO_DESIGN_LIMIT = 8192 };
typedef struct {
    char data[8192];
    size_t used;
    bool overflow;
} studio_output;
const char *studio_init(const char *approved, const char *engine, const char *guard);
bool studio_approve(const char *body, size_t size, char *why, size_t capacity);
bool studio_drive_update(const studio_drive *drive, char *why, size_t capacity);
bool studio_hold(uint32_t id);
void studio_status(studio_output *out);
void studio_sheet(studio_output *out);

#endif
