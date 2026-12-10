#include <stddef.h>
#include <stdint.h>

#include "corely/dl_frame.h"
#include "corely/status.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static uint8_t storage[716];
static dl_frame_t frame;

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    size_t at = 1U;

    if ((size < 2U) || (dl_frame_init(&frame, storage, sizeof(storage)) != CORELY_OK) ||
        (dl_frame_set_limit(&frame, 1U + data[0]) != CORELY_OK))
    {
        return 0;
    }
    size_t piece = 1U + (data[0] % 32U);
    while (at < size)
    {
        size_t used = 0U;
        size_t left = size - at;
        corely_status_t status =
            dl_frame_feed(&frame, &data[at], (left < piece) ? left : piece, &used);
        if ((used == 0U) || (frame.length > frame.limit) ||
            ((status == CORELY_E_TOO_LARGE) != (frame.complete && frame.too_long)))
        {
            __builtin_trap();
        }
        at += used;
    }
    return 0;
}
