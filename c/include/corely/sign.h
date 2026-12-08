#ifndef CORELY_SIGN_H
#define CORELY_SIGN_H

#include <stddef.h>
#include <stdint.h>

#include "corely/port/sha256.h"
#include "corely/status.h"

#define CORELY_SIGN_SEED_BYTES 32U
#define CORELY_SIGN_PUBLIC_BYTES 32U
#define CORELY_SIGN_BYTES 64U

CORELY_MUST_CHECK corely_status_t corely_sign_public_key(
    uint8_t public_key[CORELY_SIGN_PUBLIC_BYTES], const uint8_t seed[CORELY_SIGN_SEED_BYTES]);

CORELY_MUST_CHECK corely_status_t corely_sign_message(uint8_t signature[CORELY_SIGN_BYTES],
                                                      const uint8_t seed[CORELY_SIGN_SEED_BYTES],
                                                      const uint8_t *message, size_t length);

CORELY_MUST_CHECK corely_status_t corely_sign_verify(
    const uint8_t signature[CORELY_SIGN_BYTES], const uint8_t public_key[CORELY_SIGN_PUBLIC_BYTES],
    const uint8_t *message, size_t length);

CORELY_MUST_CHECK corely_status_t corely_sign_sha256(uint8_t digest[CORELY_SHA256_BYTES],
                                                     const uint8_t *data, size_t length);

#endif
