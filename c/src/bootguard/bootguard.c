#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/bootguard.h"
#include "corely/status.h"

#define SCHEMA 1U
#define HEADER_BYTES 2U
#define MILLISECONDS_PER_SECOND 1000U

static uint8_t counted(uint8_t count)
{
    return (count < UINT8_MAX) ? (uint8_t)(count + 1U) : count;
}

static bool decide(const corely_bootguard_record_t *record)
{
    return (record->short_boots > CORELY_BOOTGUARD_SHORT_LIMIT) ||
           (record->crashes >= CORELY_BOOTGUARD_CRASH_LIMIT);
}

corely_status_t corely_bootguard_boot(corely_bootguard_t *guard,
                                      const corely_bootguard_record_t *saved,
                                      corely_boot_reason_t reason)
{
    if ((guard == NULL) || (reason < CORELY_BOOT_POWER_ON) || (reason > CORELY_BOOT_OTHER))
    {
        return CORELY_E_INVALID;
    }
    memset(guard, 0, sizeof(*guard));
    if (saved != NULL)
    {
        guard->record = *saved;
    }
    if ((reason != CORELY_BOOT_DEEP_SLEEP) && (reason != CORELY_BOOT_POWER_ON))
    {
        guard->record.short_boots = counted(guard->record.short_boots);
        guard->changed = true;
    }
    if ((reason == CORELY_BOOT_PANIC) || (reason == CORELY_BOOT_WATCHDOG))
    {
        guard->record.crashes = counted(guard->record.crashes);
    }
    guard->safe_mode = decide(&guard->record);
    return CORELY_OK;
}

void corely_bootguard_stable(corely_bootguard_t *guard)
{
    if ((guard == NULL) || guard->stable)
    {
        return;
    }
    guard->stable = true;
    if (guard->record.short_boots != 0U)
    {
        guard->record.short_boots = 0U;
        guard->changed = true;
    }
}

void corely_bootguard_ran(corely_bootguard_t *guard, uint32_t elapsed_ms)
{
    if ((guard == NULL) || (guard->record.crashes == 0U))
    {
        return;
    }
    uint32_t seconds = elapsed_ms / MILLISECONDS_PER_SECOND;
    uint32_t room = UINT32_MAX - guard->record.crash_uptime_s;
    guard->record.crash_uptime_s += (seconds < room) ? seconds : room;
    if (guard->record.crash_uptime_s >= CORELY_BOOTGUARD_CRASH_WINDOW_S)
    {
        guard->record.crashes = 0U;
        guard->record.crash_uptime_s = 0U;
    }
    guard->changed = true;
}

void corely_bootguard_ending(corely_bootguard_t *guard, uint32_t elapsed_ms)
{
    corely_bootguard_stable(guard);
    corely_bootguard_ran(guard, elapsed_ms);
}

void corely_bootguard_clear(corely_bootguard_t *guard)
{
    if (guard == NULL)
    {
        return;
    }
    memset(&guard->record, 0, sizeof(guard->record));
    guard->changed = true;
}

bool corely_bootguard_take(corely_bootguard_t *guard, corely_bootguard_record_t *record)
{
    if ((guard == NULL) || (record == NULL) || !guard->changed)
    {
        return false;
    }
    *record = guard->record;
    guard->changed = false;
    return true;
}

void corely_bootguard_encode(const corely_bootguard_record_t *record,
                             uint8_t out[CORELY_BOOTGUARD_RECORD_BYTES])
{
    if ((record == NULL) || (out == NULL))
    {
        return;
    }
    out[0] = SCHEMA;
    out[1] = CORELY_BOOTGUARD_RECORD_BYTES;
    out[2] = record->short_boots;
    out[3] = record->crashes;
    for (uint32_t i = 0U; i < 4U; i++)
    {
        out[4U + i] = (uint8_t)((record->crash_uptime_s >> (8U * i)) & 0xFFU);
    }
}

corely_status_t corely_bootguard_decode(corely_bootguard_record_t *record, const uint8_t *data,
                                        size_t length)
{
    uint8_t padded[CORELY_BOOTGUARD_RECORD_BYTES];

    if ((record == NULL) || (data == NULL))
    {
        return CORELY_E_INVALID;
    }
    if ((length < HEADER_BYTES) || (data[0] != SCHEMA) || (data[1] != length))
    {
        return CORELY_E_INVALID;
    }
    memset(padded, 0, sizeof(padded));
    memcpy(padded, data, (length < sizeof(padded)) ? length : sizeof(padded));
    record->short_boots = padded[2];
    record->crashes = padded[3];
    record->crash_uptime_s = 0U;
    for (uint32_t i = 0U; i < 4U; i++)
    {
        record->crash_uptime_s |= (uint32_t)padded[4U + i] << (8U * i);
    }
    return CORELY_OK;
}
