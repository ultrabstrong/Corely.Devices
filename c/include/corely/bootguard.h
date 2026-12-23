#ifndef CORELY_BOOTGUARD_H
#define CORELY_BOOTGUARD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_BOOTGUARD_STABLE_MS 60000U
#define CORELY_BOOTGUARD_SHORT_LIMIT 3U
#define CORELY_BOOTGUARD_CRASH_LIMIT 6U
#define CORELY_BOOTGUARD_CRASH_WINDOW_S 86400U
#define CORELY_BOOTGUARD_RECORD_BYTES 8U

typedef enum
{
    CORELY_BOOT_POWER_ON = 1,
    CORELY_BOOT_DEEP_SLEEP,
    CORELY_BOOT_PANIC,
    CORELY_BOOT_WATCHDOG,
    CORELY_BOOT_BROWNOUT,
    CORELY_BOOT_OTHER
} corely_boot_reason_t;

typedef struct
{
    uint8_t short_boots;
    uint8_t crashes;
    uint32_t crash_uptime_s;
} corely_bootguard_record_t;

typedef struct
{
    corely_bootguard_record_t record;
    bool safe_mode;
    bool stable;
    bool changed;
} corely_bootguard_t;

CORELY_MUST_CHECK corely_status_t corely_bootguard_boot(corely_bootguard_t *guard,
                                                        const corely_bootguard_record_t *saved,
                                                        corely_boot_reason_t reason);

void corely_bootguard_stable(corely_bootguard_t *guard);

void corely_bootguard_ran(corely_bootguard_t *guard, uint32_t elapsed_ms);

void corely_bootguard_ending(corely_bootguard_t *guard, uint32_t elapsed_ms);

void corely_bootguard_clear(corely_bootguard_t *guard);

bool corely_bootguard_take(corely_bootguard_t *guard, corely_bootguard_record_t *record);

void corely_bootguard_encode(const corely_bootguard_record_t *record,
                             uint8_t out[CORELY_BOOTGUARD_RECORD_BYTES]);

CORELY_MUST_CHECK corely_status_t corely_bootguard_decode(corely_bootguard_record_t *record,
                                                          const uint8_t *data, size_t length);

#endif
