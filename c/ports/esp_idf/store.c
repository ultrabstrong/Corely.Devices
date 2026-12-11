#include "corely/port/store.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/status.h"
#include "nvs.h"
#include "records.h"

_Static_assert(CORELY_STORE_KEY_MAX == (NVS_KEY_NAME_MAX_SIZE - 1), "a store key fits NVS");

static bool is_key(const char *key)
{
    size_t length = (key != NULL) ? strnlen(key, CORELY_STORE_KEY_MAX + 1U) : 0U;

    return (length > 0U) && (length <= CORELY_STORE_KEY_MAX);
}

corely_status_t corely_store_get(const char *key, uint8_t *out, size_t capacity, size_t *length)
{
    if (!is_key(key) || (out == NULL) || (length == NULL))
    {
        return CORELY_E_INVALID;
    }
    return esp_record_get(ESP_RECORDS_STORE, key, out, capacity, length);
}

corely_status_t corely_store_set(const char *key, const uint8_t *value, size_t length)
{
    if (!is_key(key) || (value == NULL))
    {
        return CORELY_E_INVALID;
    }
    if (length > CORELY_STORE_VALUE_MAX)
    {
        return CORELY_E_TOO_LARGE;
    }
    return esp_record_set(ESP_RECORDS_STORE, key, value, length);
}

corely_status_t corely_store_erase(const char *key)
{
    return is_key(key) ? esp_record_erase(ESP_RECORDS_STORE, key) : CORELY_E_INVALID;
}

corely_status_t corely_store_erase_all(void)
{
    return esp_records_erase(ESP_RECORDS_STORE);
}
