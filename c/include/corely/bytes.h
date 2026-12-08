#ifndef CORELY_BYTES_H
#define CORELY_BYTES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

typedef struct
{
    uint8_t *data;
    size_t length;
    size_t capacity;
} corely_bytes_t;

void corely_bytes_init(corely_bytes_t *bytes, uint8_t *storage, size_t capacity);
void corely_bytes_clear(corely_bytes_t *bytes);
size_t corely_bytes_free(const corely_bytes_t *bytes);
CORELY_MUST_CHECK corely_status_t corely_bytes_append(corely_bytes_t *bytes, const uint8_t *data,
                                                      size_t length);
CORELY_MUST_CHECK corely_status_t corely_bytes_append_byte(corely_bytes_t *bytes, uint8_t value);
CORELY_MUST_CHECK corely_status_t corely_bytes_drop_front(corely_bytes_t *bytes, size_t count);
bool corely_bytes_equal(const corely_bytes_t *bytes, const uint8_t *data, size_t length);

#endif
