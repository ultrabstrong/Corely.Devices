#ifndef ESP_RECORDS_H
#define ESP_RECORDS_H

#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

#define ESP_RECORDS_DEVICE "device"
#define ESP_RECORDS_STORE "store"

CORELY_MUST_CHECK corely_status_t esp_record_get(const char *space, const char *key, uint8_t *out,
                                                 size_t capacity, size_t *length);

CORELY_MUST_CHECK corely_status_t esp_record_set(const char *space, const char *key,
                                                 const uint8_t *value, size_t length);

CORELY_MUST_CHECK corely_status_t esp_record_erase(const char *space, const char *key);

CORELY_MUST_CHECK corely_status_t esp_records_erase(const char *space);

#endif
