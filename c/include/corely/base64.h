#ifndef CORELY_BASE64_H
#define CORELY_BASE64_H

#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_BASE64_LENGTH(bytes) ((((size_t)(bytes) + 2U) / 3U) * 4U)

CORELY_MUST_CHECK corely_status_t corely_base64_encode(char *out, size_t capacity,
                                                       const uint8_t *data, size_t length,
                                                       size_t *written);

CORELY_MUST_CHECK corely_status_t corely_base64_decode(uint8_t *out, size_t capacity,
                                                       const char *text, size_t length,
                                                       size_t *written);

#endif
