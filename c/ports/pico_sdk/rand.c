#include "corely/port/rand.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/port/sha256.h"
#include "corely/status.h"
#include "pico/rand.h"

#define DRAWS 8U

static corely_status_t fill_block(uint8_t block[CORELY_SHA256_BYTES])
{
    uint64_t draws[DRAWS];
    corely_sha256_t hash;

    for (size_t i = 0U; i < DRAWS; i++)
    {
        draws[i] = get_rand_64();
    }
    corely_status_t status = corely_sha256_start(&hash);
    if (status == CORELY_OK)
    {
        status = corely_sha256_update(&hash, (const uint8_t *)draws, sizeof(draws));
    }
    if (status == CORELY_OK)
    {
        status = corely_sha256_finish(&hash, block);
    }
    return status;
}

corely_status_t corely_rand_fill(uint8_t *out, size_t length)
{
    uint8_t block[CORELY_SHA256_BYTES];
    size_t filled = 0U;

    if (out == NULL)
    {
        return CORELY_E_INVALID;
    }
    while (filled < length)
    {
        size_t left = length - filled;
        size_t part = (left < sizeof(block)) ? left : sizeof(block);
        corely_status_t status = fill_block(block);

        if (status != CORELY_OK)
        {
            return status;
        }
        memcpy(&out[filled], block, part);
        filled += part;
    }
    return CORELY_OK;
}
