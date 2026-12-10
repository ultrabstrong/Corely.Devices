#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/base64.h"
#include "corely/dl_identity.h"
#include "corely/port/sha256.h"
#include "corely/sign.h"
#include "corely/status.h"

corely_status_t dl_identity_init(dl_identity_t *identity,
                                 const uint8_t seed[CORELY_SIGN_SEED_BYTES])
{
    uint8_t public_key[CORELY_SIGN_PUBLIC_BYTES];
    size_t written = 0U;

    if ((identity == NULL) || (seed == NULL))
    {
        return CORELY_E_INVALID;
    }
    corely_status_t status = corely_sign_public_key(public_key, seed);
    if (status == CORELY_OK)
    {
        status = corely_base64_encode(identity->public_key, DL_IDENTITY_KEY_LENGTH, public_key,
                                      sizeof(public_key), &written);
    }
    if (status == CORELY_OK)
    {
        identity->public_key[written] = '\0';
        memcpy(identity->seed, seed, sizeof(identity->seed));
    }
    return status;
}

corely_status_t dl_identity_sign(const dl_identity_t *identity,
                                 const uint8_t digest[CORELY_SHA256_BYTES],
                                 char signature[DL_IDENTITY_SIGNATURE_LENGTH + 1U])
{
    uint8_t raw[CORELY_SIGN_BYTES];
    size_t written = 0U;

    if ((identity == NULL) || (digest == NULL) || (signature == NULL))
    {
        return CORELY_E_INVALID;
    }
    corely_status_t status = corely_sign_message(raw, identity->seed, digest, CORELY_SHA256_BYTES);
    if (status == CORELY_OK)
    {
        status = corely_base64_encode(signature, DL_IDENTITY_SIGNATURE_LENGTH, raw, sizeof(raw),
                                      &written);
    }
    if (status == CORELY_OK)
    {
        signature[written] = '\0';
    }
    return status;
}
