#include "corely/time.h"

#include <stdbool.h>
#include <stdint.h>

uint32_t corely_ms_since(uint32_t now_ms, uint32_t then_ms)
{
    return now_ms - then_ms;
}

bool corely_ms_elapsed(uint32_t now_ms, uint32_t start_ms, uint32_t duration_ms)
{
    return corely_ms_since(now_ms, start_ms) >= duration_ms;
}
