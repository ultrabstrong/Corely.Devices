#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/dl_frame.h"
#include "corely/status.h"

static const uint8_t newline = 0x0AU;

corely_status_t dl_frame_init(dl_frame_t *frame, uint8_t *storage, size_t capacity)
{
    if ((frame == NULL) || (storage == NULL) || (capacity == 0U))
    {
        return CORELY_E_INVALID;
    }
    frame->line = storage;
    frame->capacity = capacity;
    frame->limit = (capacity < DL_FRAME_LINE_MAX) ? capacity : DL_FRAME_LINE_MAX;
    dl_frame_reset(frame);
    return CORELY_OK;
}

corely_status_t dl_frame_set_limit(dl_frame_t *frame, size_t limit)
{
    if ((frame == NULL) || (limit == 0U))
    {
        return CORELY_E_INVALID;
    }
    if (limit > frame->capacity)
    {
        return CORELY_E_TOO_LARGE;
    }
    frame->limit = limit;
    dl_frame_reset(frame);
    return CORELY_OK;
}

void dl_frame_reset(dl_frame_t *frame)
{
    frame->length = 0U;
    frame->too_long = false;
    frame->complete = false;
}

static void keep(dl_frame_t *frame, const uint8_t *data, size_t length)
{
    size_t room = frame->limit - frame->length;
    size_t kept = length;

    if (length > room)
    {
        frame->too_long = true;
        kept = room;
    }
    if (kept > 0U)
    {
        memcpy(&frame->line[frame->length], data, kept);
        frame->length += kept;
    }
}

corely_status_t dl_frame_feed(dl_frame_t *frame, const uint8_t *data, size_t length, size_t *used)
{
    if ((frame == NULL) || (used == NULL) || ((data == NULL) && (length > 0U)))
    {
        return CORELY_E_INVALID;
    }
    if (frame->complete)
    {
        dl_frame_reset(frame);
    }
    size_t at = 0U;
    while ((at < length) && (!frame->complete))
    {
        const uint8_t *end = memchr(&data[at], newline, length - at);
        size_t part = (end == NULL) ? (length - at) : (size_t)(end - &data[at]);
        keep(frame, &data[at], part);
        at += part;
        if (end != NULL)
        {
            at++;
            frame->complete = frame->length > 0U;
        }
    }
    *used = at;
    return (frame->complete && frame->too_long) ? CORELY_E_TOO_LARGE : CORELY_OK;
}
