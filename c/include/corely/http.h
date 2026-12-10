#ifndef CORELY_HTTP_H
#define CORELY_HTTP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/port/https.h"
#include "corely/status.h"

#define CORELY_HTTP_HOST_MAX 127U
#define CORELY_HTTP_LINE_MAX 255U
#define CORELY_HTTP_HEAD_MAX 16384U

typedef struct
{
    char host[CORELY_HTTP_HOST_MAX + 1U];
    uint16_t port;
    const char *target;
} corely_http_url_t;

typedef enum
{
    CORELY_HTTP_STATUS_LINE,
    CORELY_HTTP_HEADERS,
    CORELY_HTTP_BODY_SIZED,
    CORELY_HTTP_BODY_TO_CLOSE,
    CORELY_HTTP_CHUNK_SIZE,
    CORELY_HTTP_CHUNK_DATA,
    CORELY_HTTP_CHUNK_END,
    CORELY_HTTP_TRAILERS,
    CORELY_HTTP_DONE
} corely_http_state_t;

typedef struct
{
    const corely_https_request_t *request;
    corely_http_state_t state;
    corely_status_t status;
    uint16_t code;
    bool no_body;
    bool sized;
    bool chunked;
    size_t left;
    size_t length;
    size_t head_bytes;
    bool line_cut;
    size_t line_length;
    char line[CORELY_HTTP_LINE_MAX + 1U];
} corely_http_reader_t;

CORELY_MUST_CHECK corely_status_t corely_http_url(corely_http_url_t *parsed, const char *url);

CORELY_MUST_CHECK corely_status_t corely_http_head(char *out, size_t capacity, size_t *length,
                                                   const corely_https_request_t *request,
                                                   const corely_http_url_t *url);

void corely_http_reader_start(corely_http_reader_t *reader, const corely_https_request_t *request);

CORELY_MUST_CHECK corely_status_t corely_http_reader_feed(corely_http_reader_t *reader,
                                                          const uint8_t *data, size_t length);

bool corely_http_reader_done(const corely_http_reader_t *reader);

CORELY_MUST_CHECK corely_status_t corely_http_reader_close(corely_http_reader_t *reader);

#endif
