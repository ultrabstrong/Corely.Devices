#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/host/power.h"
#include "corely/port/power.h"
#include "corely/status.h"

static corely_host_power_t state;
static corely_sleep_t asleep;
static corely_reset_t last_reset;
static char last_reason[CORELY_POWER_REASON_MAX + 1U];
static uint32_t woken;
static bool usb;
static bool dozing;
static corely_crash_t left;
static bool crashed;

static void keep_reason(const char *reason)
{
    size_t length = strlen(reason);

    length = (length < CORELY_POWER_REASON_MAX) ? length : CORELY_POWER_REASON_MAX;
    memcpy(last_reason, reason, length);
    last_reason[length] = '\0';
}

void corely_host_power_reset(void)
{
    state = CORELY_HOST_POWER_RUNNING;
    memset(&asleep, 0, sizeof(asleep));
    last_reset = CORELY_RESET_POWER_ON;
    last_reason[0] = '\0';
    woken = 0U;
    usb = false;
    dozing = false;
    crashed = false;
}

void corely_host_power_set_usb(bool present)
{
    usb = present;
}

void corely_host_power_crash(corely_reset_t reset, const char *reason)
{
    last_reset = reset;
    dozing = false;
    woken = 0U;
    keep_reason(reason);
    state = CORELY_HOST_POWER_RESTARTED;
}

void corely_host_power_wake(uint32_t woken_by)
{
    if (state == CORELY_HOST_POWER_ASLEEP)
    {
        woken = woken_by;
        state = CORELY_HOST_POWER_RUNNING;
    }
}

void corely_host_power_boot(void)
{
    state = CORELY_HOST_POWER_RUNNING;
}

corely_host_power_t corely_host_power_state(void)
{
    return state;
}

const corely_sleep_t *corely_host_power_sleep(void)
{
    return &asleep;
}

corely_reset_t corely_power_reset(void)
{
    return last_reset;
}

const char *corely_power_reason(void)
{
    return last_reason;
}

uint32_t corely_power_woken_by(void)
{
    return woken;
}

bool corely_power_usb(void)
{
    return usb;
}

corely_status_t corely_power_doze(bool allowed)
{
    dozing = allowed;
    return CORELY_OK;
}

bool corely_host_power_dozing(void)
{
    return dozing;
}

void corely_power_sleep(const corely_sleep_t *sleep)
{
    asleep = *sleep;
    last_reset = CORELY_RESET_DEEP_SLEEP;
    dozing = false;
    last_reason[0] = '\0';
    state = CORELY_HOST_POWER_ASLEEP;
}

void corely_power_restart(const char *reason)
{
    last_reset = CORELY_RESET_RESTART;
    dozing = false;
    woken = 0U;
    keep_reason(reason);
    state = CORELY_HOST_POWER_RESTARTED;
}

void corely_host_power_leave_crash(const corely_crash_t *crash)
{
    left = *crash;
    crashed = true;
}

bool corely_power_crash(corely_crash_t *crash)
{
    if (crashed)
    {
        *crash = left;
    }
    return crashed;
}

void corely_power_forget_crash(void)
{
    crashed = false;
}
