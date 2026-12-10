#ifndef CORELY_HOST_HTTPS_H
#define CORELY_HOST_HTTPS_H

#include <stddef.h>
#include <stdint.h>

#include "corely/port/https.h"
#include "corely/status.h"

typedef struct
{
    corely_status_t status;
    uint16_t code;
    const corely_https_header_t *headers;
    size_t header_count;
    const uint8_t *body;
    size_t body_length;
} corely_host_https_answer_t;

void corely_host_https_reset(void);

const corely_https_request_t *corely_host_https_request(void);

CORELY_MUST_CHECK corely_status_t
corely_host_https_answer(const corely_host_https_answer_t *answer);

#endif
