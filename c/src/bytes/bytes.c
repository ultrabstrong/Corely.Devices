#include "corely/bytes.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/status.h"

void corely_bytes_init(corely_bytes_t *bytes, uint8_t *storage, size_t capacity)
{
    bytes->data = storage;
    bytes->length = 0U;
    bytes->capacity = (storage == NULL) ? 0U : capacity;
}

void corely_bytes_clear(corely_bytes_t *bytes)
{
    bytes->length = 0U;
}

size_t corely_bytes_free(const corely_bytes_t *bytes)
{
    return bytes->capacity - bytes->length;
}

corely_status_t corely_bytes_append(corely_bytes_t *bytes, const uint8_t *data, size_t length)
{
    if ((data == NULL) && (length > 0U))
    {
        return CORELY_E_INVALID;
    }
    if (length > corely_bytes_free(bytes))
    {
        return CORELY_E_TOO_LARGE;
    }
    if (length > 0U)
    {
        memcpy(&bytes->data[bytes->length], data, length);
        bytes->length += length;
    }
    return CORELY_OK;
}

corely_status_t corely_bytes_append_byte(corely_bytes_t *bytes, uint8_t value)
{
    return corely_bytes_append(bytes, &value, 1U);
}

corely_status_t corely_bytes_drop_front(corely_bytes_t *bytes, size_t count)
{
    if (count > bytes->length)
    {
        return CORELY_E_INVALID;
    }
    if (count < bytes->length)
    {
        memmove(bytes->data, &bytes->data[count], bytes->length - count);
    }
    bytes->length -= count;
    return CORELY_OK;
}

bool corely_bytes_equal(const corely_bytes_t *bytes, const uint8_t *data, size_t length)
{
    if (bytes->length != length)
    {
        return false;
    }
    if (length == 0U)
    {
        return true;
    }
    return (data != NULL) && (memcmp(bytes->data, data, length) == 0);
}
