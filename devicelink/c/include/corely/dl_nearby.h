#ifndef CORELY_DL_NEARBY_H
#define CORELY_DL_NEARBY_H

#include <stdbool.h>
#include <stdint.h>

#include "corely/dl_text.h"

#define DL_NEARBY_LONGEST_S 600
#define DL_NEARBY_MAC_LENGTH 12U
#define DL_NEARBY_CHALLENGE_LENGTH 32U

typedef enum
{
    DL_NEARBY_OK,
    DL_NEARBY_NO_KEY,
    DL_NEARBY_NO_TIME,
    DL_NEARBY_BAD_EXPIRES,
    DL_NEARBY_OTHER_DEVICE,
    DL_NEARBY_OTHER_CONNECTION,
    DL_NEARBY_EXPIRED,
    DL_NEARBY_TOO_LONG,
    DL_NEARBY_NOT_SIGNED,
    DL_NEARBY_RESULT_COUNT
} dl_nearby_result_t;

typedef struct
{
    dl_text_t mac;
    dl_text_t challenge;
    dl_text_t signature;
    bool has_expires;
    int64_t expires;
} dl_nearby_pass_t;

typedef struct
{
    dl_text_t mac;
    dl_text_t challenge;
    dl_text_t key;
    bool has_now;
    int64_t now;
} dl_nearby_known_t;

dl_nearby_result_t dl_nearby_check(const dl_nearby_pass_t *given, const dl_nearby_known_t *known);

const char *dl_nearby_error(dl_nearby_result_t result);

#endif
