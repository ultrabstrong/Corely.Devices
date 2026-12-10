#ifndef CORELY_RECORD_H
#define CORELY_RECORD_H

#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_RECORD_OVERHEAD 7U

typedef struct
{
    uint8_t schema;
    const void *fields;
    size_t length;
} corely_record_t;

typedef struct
{
    uint8_t schema;
    void *fields;
    size_t length;
} corely_record_target_t;

CORELY_MUST_CHECK corely_status_t corely_record_write(uint8_t *out, size_t capacity,
                                                      const corely_record_t *record,
                                                      size_t *written);

CORELY_MUST_CHECK corely_status_t corely_record_read(const uint8_t *in, size_t length,
                                                     const corely_record_target_t *target);

#endif
