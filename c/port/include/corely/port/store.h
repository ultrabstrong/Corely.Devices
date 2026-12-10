#ifndef CORELY_PORT_STORE_H
#define CORELY_PORT_STORE_H

#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_STORE_KEY_MAX 15U
#define CORELY_STORE_VALUE_MAX 4096U

CORELY_MUST_CHECK corely_status_t corely_store_get(const char *key, uint8_t *out, size_t capacity,
                                                   size_t *length);

CORELY_MUST_CHECK corely_status_t corely_store_set(const char *key, const uint8_t *value,
                                                   size_t length);

CORELY_MUST_CHECK corely_status_t corely_store_erase(const char *key);

CORELY_MUST_CHECK corely_status_t corely_store_erase_all(void);

#endif
