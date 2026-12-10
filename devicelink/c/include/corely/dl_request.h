#ifndef CORELY_DL_REQUEST_H
#define CORELY_DL_REQUEST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/dl_identity.h"
#include "corely/dl_text.h"
#include "corely/status.h"

#define DL_REQUEST_WINDOW_S 300
#define DL_REQUEST_TIME_MAX 10U

typedef enum
{
    DL_HEADER_TIME,
    DL_HEADER_SIGNATURE,
    DL_HEADER_SETTINGS_ID,
    DL_HEADER_FIRMWARE,
    DL_HEADER_NEARBY_KEY,
    DL_HEADER_COUNT
} dl_header_t;

typedef struct
{
    dl_text_t method;
    dl_text_t path;
    dl_text_t settings_id;
    dl_text_t firmware;
    const uint8_t *body;
    size_t body_length;
    int64_t time;
} dl_request_t;

typedef struct
{
    char time[DL_REQUEST_TIME_MAX + 1U];
    char signature[DL_IDENTITY_SIGNATURE_LENGTH + 1U];
} dl_request_signed_t;

CORELY_MUST_CHECK corely_status_t dl_request_sign(const dl_request_t *request,
                                                  const dl_identity_t *identity,
                                                  dl_request_signed_t *out);

CORELY_MUST_CHECK corely_status_t dl_request_header_name(char *out, size_t capacity,
                                                         dl_text_t prefix, dl_header_t header);

bool dl_request_is_header(dl_text_t name, dl_header_t header, dl_text_t prefix);

CORELY_MUST_CHECK corely_status_t dl_request_authority(char *out, size_t capacity, dl_text_t url,
                                                       size_t *written);

dl_text_t dl_request_path(dl_text_t url);

CORELY_MUST_CHECK corely_status_t dl_request_date(dl_text_t value, int64_t *seconds);

#endif
