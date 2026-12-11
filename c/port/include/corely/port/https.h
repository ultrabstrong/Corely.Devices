#ifndef CORELY_PORT_HTTPS_H
#define CORELY_PORT_HTTPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

typedef struct
{
    const char *name;
    const char *value;
} corely_https_header_t;

typedef struct
{
    const char *name;
    char *out;
    size_t capacity;
} corely_https_wanted_t;

typedef struct
{
    corely_status_t status;
    uint16_t code;
    size_t length;
} corely_https_result_t;

typedef corely_status_t (*corely_https_sink_t)(void *context, const uint8_t *data, size_t length);

typedef void (*corely_https_callback_t)(void *context, const corely_https_result_t *result);

typedef struct
{
    const char *method;
    const char *url;
    const corely_https_header_t *headers;
    size_t header_count;
    const uint8_t *body;
    size_t body_length;
    const corely_https_wanted_t *wanted;
    size_t wanted_count;
    uint8_t *out;
    size_t capacity;
    corely_https_sink_t sink;
    corely_https_callback_t callback;
    void *context;
    uint32_t timeout_ms;
    bool public_roots;
} corely_https_request_t;

CORELY_MUST_CHECK corely_status_t corely_https_init(const char *roots, size_t length);

CORELY_MUST_CHECK corely_status_t corely_https_start(const corely_https_request_t *request);

#endif
