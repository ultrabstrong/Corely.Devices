#include "corely/port/watchdog.h"

#include <stdbool.h>
#include <stdint.h>

#include "corely/status.h"
#include "hardware/watchdog.h"

#define TIMEOUT_MS_MAX 16777U

static bool started;

corely_status_t corely_watchdog_start(uint32_t timeout_ms)
{
    if ((timeout_ms == 0U) || (timeout_ms > TIMEOUT_MS_MAX))
    {
        return CORELY_E_INVALID;
    }
    if (started)
    {
        return CORELY_E_STATE;
    }
    watchdog_enable(timeout_ms, true);
    started = true;
    return CORELY_OK;
}

void corely_watchdog_feed(void)
{
    if (started)
    {
        watchdog_update();
    }
}
