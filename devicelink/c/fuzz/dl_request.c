#include <stddef.h>
#include <stdint.h>

#include "corely/dl_request.h"
#include "corely/status.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char out[32];
    size_t written = 0U;
    int64_t seconds = 0;
    dl_text_t text = {(const char *)data, size};
    dl_text_t prefix = {"X-Example", 9U};

    if ((dl_request_date(text, &seconds) == CORELY_OK) && (seconds < 0))
    {
        __builtin_trap();
    }
    if ((dl_request_authority(out, sizeof(out), text, &written) == CORELY_OK) &&
        ((written >= sizeof(out)) || (out[written] != '\0')))
    {
        __builtin_trap();
    }
    dl_text_t path = dl_request_path(text);
    if ((path.length == 0U) || (path.data[0] != '/'))
    {
        __builtin_trap();
    }
    for (int header = 0; header < DL_HEADER_COUNT; header++)
    {
        (void)dl_request_is_header(text, (dl_header_t)header, prefix);
    }
    return 0;
}
