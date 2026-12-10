#ifndef CORELY_PORT_POWER_H
#define CORELY_PORT_POWER_H

#include <stdbool.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_POWER_REASON_MAX 47U
#define CORELY_POWER_FOREVER 0U

typedef enum
{
    CORELY_RESET_POWER_ON,
    CORELY_RESET_BROWNOUT,
    CORELY_RESET_PANIC,
    CORELY_RESET_WATCHDOG,
    CORELY_RESET_DEEP_SLEEP,
    CORELY_RESET_RESTART,
    CORELY_RESET_OTHER
} corely_reset_t;

typedef struct
{
    uint32_t duration_ms;
    uint32_t wake_on_low;
} corely_sleep_t;

corely_reset_t corely_power_reset(void);

const char *corely_power_reason(void);

uint32_t corely_power_woken_by(void);

bool corely_power_usb(void);

void corely_power_sleep(const corely_sleep_t *sleep);

void corely_power_restart(const char *reason);

#endif
