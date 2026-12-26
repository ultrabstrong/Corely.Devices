#ifndef CORELY_PORT_POWER_H
#define CORELY_PORT_POWER_H

#include <stdbool.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_POWER_REASON_MAX 47U
#define CORELY_POWER_FOREVER 0U
#define CORELY_CRASH_TASK_MAX 15U
#define CORELY_CRASH_FRAMES_MAX 8U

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

typedef struct
{
    char task[CORELY_CRASH_TASK_MAX + 1U];
    uint32_t address;
    uint32_t frames[CORELY_CRASH_FRAMES_MAX];
    uint8_t frame_count;
} corely_crash_t;

corely_reset_t corely_power_reset(void);

const char *corely_power_reason(void);

uint32_t corely_power_woken_by(void);

bool corely_power_crash(corely_crash_t *crash);

void corely_power_forget_crash(void);

bool corely_power_usb(void);

CORELY_MUST_CHECK corely_status_t corely_power_doze(bool allowed);

void corely_power_sleep(const corely_sleep_t *sleep);

void corely_power_restart(const char *reason);

#endif
