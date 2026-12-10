#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/host/rand.h"
#include "corely/port/rand.h"
#include "corely/status.h"

#define STEP 0x9E3779B97F4A7C15ULL

static uint64_t state;
static bool failing;

void corely_host_rand_reset(uint64_t seed)
{
    state = seed;
    failing = false;
}

void corely_host_rand_fail(bool fails)
{
    failing = fails;
}

static uint8_t next(void)
{
    state += STEP;
    uint64_t mixed = state;
    mixed = (mixed ^ (mixed >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    mixed = (mixed ^ (mixed >> 27U)) * 0x94D049BB133111EBULL;
    return (uint8_t)(mixed ^ (mixed >> 31U));
}

corely_status_t corely_rand_fill(uint8_t *out, size_t length)
{
    if (out == NULL)
    {
        return CORELY_E_INVALID;
    }
    if (failing)
    {
        return CORELY_E_IO;
    }
    for (size_t i = 0U; i < length; i++)
    {
        out[i] = next();
    }
    return CORELY_OK;
}
