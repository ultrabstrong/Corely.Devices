#ifndef CORELY_DL_IDENTITY_H
#define CORELY_DL_IDENTITY_H

#include <stdint.h>

#include "corely/base64.h"
#include "corely/port/sha256.h"
#include "corely/sign.h"
#include "corely/status.h"

#define DL_IDENTITY_ALGORITHM "ed25519"
#define DL_IDENTITY_KEY_LENGTH CORELY_BASE64_LENGTH(CORELY_SIGN_PUBLIC_BYTES)
#define DL_IDENTITY_SIGNATURE_LENGTH CORELY_BASE64_LENGTH(CORELY_SIGN_BYTES)

typedef struct
{
    uint8_t seed[CORELY_SIGN_SEED_BYTES];
    char public_key[DL_IDENTITY_KEY_LENGTH + 1U];
} dl_identity_t;

CORELY_MUST_CHECK corely_status_t dl_identity_init(dl_identity_t *identity,
                                                   const uint8_t seed[CORELY_SIGN_SEED_BYTES]);

CORELY_MUST_CHECK corely_status_t
dl_identity_sign(const dl_identity_t *identity, const uint8_t digest[CORELY_SHA256_BYTES],
                 char signature[DL_IDENTITY_SIGNATURE_LENGTH + 1U]);

#endif
