#include <stdbool.h>
#include <stdint.h>

#include "corely/host/watchdog.h"
#include "corely/port/os.h"
#include "corely/port/watchdog.h"
#include "corely/status.h"
#include "corely/time.h"

static bool started;
static uint32_t timeout;
static uint32_t fed_at;
static bool late;

static void check(void)
{
    late = late || (started && corely_ms_elapsed(corely_now_ms(), fed_at, timeout));
}

void corely_host_watchdog_reset(void)
{
    started = false;
    late = false;
}

bool corely_host_watchdog_started(void)
{
    return started;
}

bool corely_host_watchdog_expired(void)
{
    check();
    return late;
}

corely_status_t corely_watchdog_start(uint32_t timeout_ms)
{
    if (timeout_ms == 0U)
    {
        return CORELY_E_INVALID;
    }
    if (started)
    {
        return CORELY_E_STATE;
    }
    started = true;
    timeout = timeout_ms;
    fed_at = corely_now_ms();
    return CORELY_OK;
}

void corely_watchdog_feed(void)
{
    check();
    fed_at = corely_now_ms();
}
