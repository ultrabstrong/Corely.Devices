#ifndef CORELY_HOST_POWER_H
#define CORELY_HOST_POWER_H

#include <stdbool.h>
#include <stdint.h>

#include "corely/port/power.h"

typedef enum
{
    CORELY_HOST_POWER_RUNNING,
    CORELY_HOST_POWER_ASLEEP,
    CORELY_HOST_POWER_RESTARTED
} corely_host_power_t;

void corely_host_power_reset(void);

void corely_host_power_set_usb(bool present);

void corely_host_power_crash(corely_reset_t reset, const char *reason);

void corely_host_power_leave_crash(const corely_crash_t *crash);

void corely_host_power_wake(uint32_t woken_by);

void corely_host_power_boot(void);

corely_host_power_t corely_host_power_state(void);

bool corely_host_power_dozing(void);

const corely_sleep_t *corely_host_power_sleep(void);

#endif
