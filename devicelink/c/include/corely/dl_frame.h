#ifndef CORELY_DL_FRAME_H
#define CORELY_DL_FRAME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

#define DL_FRAME_LINE_MAX 512U

typedef struct
{
    uint8_t *line;
    size_t capacity;
    size_t limit;
    size_t length;
    bool too_long;
    bool complete;
} dl_frame_t;

CORELY_MUST_CHECK corely_status_t dl_frame_init(dl_frame_t *frame, uint8_t *storage,
                                                size_t capacity);

CORELY_MUST_CHECK corely_status_t dl_frame_set_limit(dl_frame_t *frame, size_t limit);

void dl_frame_reset(dl_frame_t *frame);

CORELY_MUST_CHECK corely_status_t dl_frame_feed(dl_frame_t *frame, const uint8_t *data,
                                                size_t length, size_t *used);

#endif
