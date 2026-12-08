#ifndef CORELY_PORT_SHA256_H
#define CORELY_PORT_SHA256_H

#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_SHA256_BYTES 32U
#define CORELY_SHA256_CONTEXT_WORDS 64U

typedef struct
{
    uint64_t storage[CORELY_SHA256_CONTEXT_WORDS];
} corely_sha256_t;

CORELY_MUST_CHECK corely_status_t corely_sha256_start(corely_sha256_t *context);

CORELY_MUST_CHECK corely_status_t corely_sha256_update(corely_sha256_t *context,
                                                       const uint8_t *data, size_t length);

CORELY_MUST_CHECK corely_status_t corely_sha256_finish(corely_sha256_t *context,
                                                       uint8_t digest[CORELY_SHA256_BYTES]);

#endif
