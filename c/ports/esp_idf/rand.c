#include "corely/port/rand.h"

#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"
#include "esp_random.h"

corely_status_t corely_rand_fill(uint8_t *out, size_t length)
{
    if (out == NULL)
    {
        return CORELY_E_INVALID;
    }
    esp_fill_random(out, length);
    return CORELY_OK;
}
