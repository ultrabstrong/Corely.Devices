#include "corely/port/sha256.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/status.h"
#include "psa/crypto.h"

_Static_assert(sizeof(psa_hash_operation_t) <= sizeof(corely_sha256_t),
               "corely_sha256_t is too small");

static psa_hash_operation_t *operation(corely_sha256_t *context)
{
    return (psa_hash_operation_t *)(void *)context->storage;
}

corely_status_t corely_sha256_start(corely_sha256_t *context)
{
    if (context == NULL)
    {
        return CORELY_E_INVALID;
    }
    memset(context, 0, sizeof(*context));
    if ((psa_crypto_init() != PSA_SUCCESS) ||
        (psa_hash_setup(operation(context), PSA_ALG_SHA_256) != PSA_SUCCESS))
    {
        return CORELY_E_IO;
    }
    return CORELY_OK;
}

corely_status_t corely_sha256_update(corely_sha256_t *context, const uint8_t *data, size_t length)
{
    if ((context == NULL) || ((data == NULL) && (length > 0U)))
    {
        return CORELY_E_INVALID;
    }
    if ((length > 0U) && (psa_hash_update(operation(context), data, length) != PSA_SUCCESS))
    {
        return CORELY_E_IO;
    }
    return CORELY_OK;
}

corely_status_t corely_sha256_finish(corely_sha256_t *context, uint8_t digest[CORELY_SHA256_BYTES])
{
    size_t length = 0U;

    if ((context == NULL) || (digest == NULL))
    {
        return CORELY_E_INVALID;
    }
    psa_status_t status = psa_hash_finish(operation(context), digest, CORELY_SHA256_BYTES, &length);
    (void)psa_hash_abort(operation(context));
    memset(context, 0, sizeof(*context));
    return ((status == PSA_SUCCESS) && (length == CORELY_SHA256_BYTES)) ? CORELY_OK : CORELY_E_IO;
}
