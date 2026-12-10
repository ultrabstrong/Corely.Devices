#ifndef CORELY_DL_SESSION_H
#define CORELY_DL_SESSION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/base64.h"
#include "corely/sign.h"
#include "corely/status.h"

#define DL_SESSION_LINK 3U
#define DL_SESSION_REQUEST_MAX 512U
#define DL_SESSION_REPLY_MAX 1024U

#define DL_SESSION_KEY_BYTES 32U
#define DL_SESSION_CHALLENGE_LENGTH 32U
#define DL_SESSION_COUNTER_BYTES 8U
#define DL_SESSION_TAG_BYTES 16U
#define DL_SESSION_OVERHEAD (DL_SESSION_COUNTER_BYTES + DL_SESSION_TAG_BYTES)

#define DL_SESSION_LINE_LENGTH(plaintext) CORELY_BASE64_LENGTH((plaintext) + DL_SESSION_OVERHEAD)
#define DL_SESSION_REQUEST_LINE_MAX DL_SESSION_LINE_LENGTH(DL_SESSION_REQUEST_MAX)
#define DL_SESSION_REPLY_LINE_MAX (DL_SESSION_LINE_LENGTH(DL_SESSION_REPLY_MAX) + 1U)

#define DL_SESSION_SHARE_LENGTH CORELY_BASE64_LENGTH(DL_SESSION_KEY_BYTES)
#define DL_SESSION_SIGNATURE_LENGTH CORELY_BASE64_LENGTH(CORELY_SIGN_BYTES)

typedef struct
{
    uint8_t receive_key[DL_SESSION_KEY_BYTES];
    uint8_t send_key[DL_SESSION_KEY_BYTES];
    uint64_t received;
    uint64_t sent;
    bool active;
} dl_session_t;

typedef struct
{
    const uint8_t *seed;
    const uint8_t *secret;
    const char *challenge;
    const char *share;
    size_t share_length;
} dl_session_hello_t;

typedef struct
{
    char share[DL_SESSION_SHARE_LENGTH + 1U];
    char session[DL_SESSION_SIGNATURE_LENGTH + 1U];
} dl_session_answer_t;

typedef struct
{
    const uint8_t *data;
    size_t length;
} dl_session_text_t;

void dl_session_end(dl_session_t *session);

CORELY_MUST_CHECK corely_status_t dl_session_start(dl_session_t *session,
                                                   const dl_session_hello_t *hello,
                                                   dl_session_answer_t *answer);

CORELY_MUST_CHECK corely_status_t dl_session_open(dl_session_t *session, uint8_t *line,
                                                  size_t length, dl_session_text_t *plaintext);

CORELY_MUST_CHECK corely_status_t dl_session_seal(dl_session_t *session,
                                                  const dl_session_text_t *plaintext, char *line,
                                                  size_t capacity, size_t *written);

#endif
