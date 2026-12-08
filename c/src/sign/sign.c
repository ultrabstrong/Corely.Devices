#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/port/sha256.h"
#include "corely/sign.h"
#include "corely/status.h"
#include "monocypher-ed25519.h"
#include "monocypher.h"

#define SECRET_BYTES 64U

static const uint8_t nothing[1] = {0U};

static void expand(uint8_t secret[SECRET_BYTES], uint8_t public_key[CORELY_SIGN_PUBLIC_BYTES],
                   const uint8_t seed[CORELY_SIGN_SEED_BYTES])
{
    uint8_t copy[CORELY_SIGN_SEED_BYTES];

    memcpy(copy, seed, sizeof(copy));
    crypto_ed25519_key_pair(secret, public_key, copy);
}

corely_status_t corely_sign_public_key(uint8_t public_key[CORELY_SIGN_PUBLIC_BYTES],
                                       const uint8_t seed[CORELY_SIGN_SEED_BYTES])
{
    uint8_t secret[SECRET_BYTES];

    if ((public_key == NULL) || (seed == NULL))
    {
        return CORELY_E_INVALID;
    }
    expand(secret, public_key, seed);
    crypto_wipe(secret, sizeof(secret));
    return CORELY_OK;
}

corely_status_t corely_sign_message(uint8_t signature[CORELY_SIGN_BYTES],
                                    const uint8_t seed[CORELY_SIGN_SEED_BYTES],
                                    const uint8_t *message, size_t length)
{
    uint8_t secret[SECRET_BYTES];
    uint8_t public_key[CORELY_SIGN_PUBLIC_BYTES];

    if ((signature == NULL) || (seed == NULL) || ((message == NULL) && (length > 0U)))
    {
        return CORELY_E_INVALID;
    }
    expand(secret, public_key, seed);
    crypto_ed25519_sign(signature, secret, (message == NULL) ? nothing : message, length);
    crypto_wipe(secret, sizeof(secret));
    return CORELY_OK;
}

corely_status_t corely_sign_verify(const uint8_t signature[CORELY_SIGN_BYTES],
                                   const uint8_t public_key[CORELY_SIGN_PUBLIC_BYTES],
                                   const uint8_t *message, size_t length)
{
    if ((signature == NULL) || (public_key == NULL) || ((message == NULL) && (length > 0U)))
    {
        return CORELY_E_INVALID;
    }
    if (crypto_ed25519_check(signature, public_key, (message == NULL) ? nothing : message,
                             length) != 0)
    {
        return CORELY_E_AUTH;
    }
    return CORELY_OK;
}

corely_status_t corely_sign_sha256(uint8_t digest[CORELY_SHA256_BYTES], const uint8_t *data,
                                   size_t length)
{
    corely_sha256_t context;
    corely_status_t status = corely_sha256_start(&context);

    if (status == CORELY_OK)
    {
        status = corely_sha256_update(&context, data, length);
    }
    if (status == CORELY_OK)
    {
        status = corely_sha256_finish(&context, digest);
    }
    return status;
}
