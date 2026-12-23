#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/host/store.h"
#include "corely/port/store.h"
#include "corely/status.h"

typedef struct
{
    char key[CORELY_STORE_KEY_MAX + 1U];
    uint8_t value[CORELY_STORE_VALUE_MAX];
    size_t length;
} record_t;

static record_t records[CORELY_HOST_STORE_RECORDS];
static bool failing;
static uint32_t writes;
static uint32_t allowed = UINT32_MAX;

void corely_host_store_reset(void)
{
    memset(records, 0, sizeof(records));
    failing = false;
    writes = 0U;
    allowed = UINT32_MAX;
}

void corely_host_store_fail(bool fails)
{
    failing = fails;
}

void corely_host_store_fail_after(uint32_t changes)
{
    allowed = changes;
}

uint32_t corely_host_store_writes(void)
{
    return writes;
}

static bool may_change(void)
{
    if (failing || (allowed == 0U))
    {
        return false;
    }
    allowed -= (allowed == UINT32_MAX) ? 0U : 1U;
    return true;
}

static bool is_key(const char *key)
{
    size_t length = (key == NULL) ? 0U : strlen(key);

    return (length > 0U) && (length <= CORELY_STORE_KEY_MAX);
}

static record_t *find(const char *key)
{
    for (size_t i = 0U; i < CORELY_HOST_STORE_RECORDS; i++)
    {
        if (strcmp(records[i].key, key) == 0)
        {
            return &records[i];
        }
    }
    return NULL;
}

corely_status_t corely_store_get(const char *key, uint8_t *out, size_t capacity, size_t *length)
{
    if ((!is_key(key)) || (out == NULL) || (length == NULL))
    {
        return CORELY_E_INVALID;
    }
    if (failing)
    {
        return CORELY_E_IO;
    }
    const record_t *record = find(key);
    if (record == NULL)
    {
        return CORELY_E_NOT_FOUND;
    }
    *length = record->length;
    if (record->length > capacity)
    {
        return CORELY_E_TOO_LARGE;
    }
    memcpy(out, record->value, record->length);
    return CORELY_OK;
}

corely_status_t corely_store_set(const char *key, const uint8_t *value, size_t length)
{
    if ((!is_key(key)) || (value == NULL))
    {
        return CORELY_E_INVALID;
    }
    if (length > CORELY_STORE_VALUE_MAX)
    {
        return CORELY_E_TOO_LARGE;
    }
    if (!may_change())
    {
        return CORELY_E_IO;
    }
    record_t *record = find(key);
    if (record == NULL)
    {
        record = find("");
    }
    if (record == NULL)
    {
        return CORELY_E_FULL;
    }
    memcpy(record->key, key, strlen(key) + 1U);
    memcpy(record->value, value, length);
    record->length = length;
    writes++;
    return CORELY_OK;
}

corely_status_t corely_store_erase(const char *key)
{
    if (!is_key(key))
    {
        return CORELY_E_INVALID;
    }
    if (!may_change())
    {
        return CORELY_E_IO;
    }
    record_t *record = find(key);
    if (record != NULL)
    {
        memset(record, 0, sizeof(*record));
        writes++;
    }
    return CORELY_OK;
}

corely_status_t corely_store_erase_all(void)
{
    if (!may_change())
    {
        return CORELY_E_IO;
    }
    memset(records, 0, sizeof(records));
    writes++;
    return CORELY_OK;
}
