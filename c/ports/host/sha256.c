#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/port/sha256.h"
#include "corely/status.h"
#include "mbedtls/sha256.h"

_Static_assert(sizeof(mbedtls_sha256_context) <= sizeof(corely_sha256_t),
               "corely_sha256_t is too small");

static mbedtls_sha256_context *host_context(corely_sha256_t *context)
{
    return (mbedtls_sha256_context *)(void *)context->storage;
}

corely_status_t corely_sha256_start(corely_sha256_t *context)
{
    if (context == NULL)
    {
        return CORELY_E_INVALID;
    }
    mbedtls_sha256_init(host_context(context));
    if (mbedtls_sha256_starts(host_context(context), 0) != 0)
    {
        mbedtls_sha256_free(host_context(context));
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
    if ((length > 0U) && (mbedtls_sha256_update(host_context(context), data, length) != 0))
    {
        return CORELY_E_IO;
    }
    return CORELY_OK;
}

corely_status_t corely_sha256_finish(corely_sha256_t *context, uint8_t digest[CORELY_SHA256_BYTES])
{
    if ((context == NULL) || (digest == NULL))
    {
        return CORELY_E_INVALID;
    }
    int result = mbedtls_sha256_finish(host_context(context), digest);
    mbedtls_sha256_free(host_context(context));
    memset(context, 0, sizeof(*context));
    return (result == 0) ? CORELY_OK : CORELY_E_IO;
}
