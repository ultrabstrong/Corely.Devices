#include "corely/record.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/crc.h"
#include "corely/status.h"

#define HEADER_BYTES 3U
#define CRC_BYTES 4U
#define BYTE_BITS 8U

static void put_crc(uint8_t *out, uint32_t crc)
{
    for (size_t i = 0U; i < CRC_BYTES; i++)
    {
        out[i] = (uint8_t)(crc >> (BYTE_BITS * i));
    }
}

static uint32_t get_crc(const uint8_t *in)
{
    uint32_t crc = 0U;

    for (size_t i = 0U; i < CRC_BYTES; i++)
    {
        crc |= (uint32_t)in[i] << (BYTE_BITS * i);
    }
    return crc;
}

corely_status_t corely_record_write(uint8_t *out, size_t capacity, const corely_record_t *record,
                                    size_t *written)
{
    if ((out == NULL) || (record == NULL) || (written == NULL) || (record->fields == NULL))
    {
        return CORELY_E_INVALID;
    }
    if ((record->length > UINT16_MAX) || (capacity < (record->length + CORELY_RECORD_OVERHEAD)))
    {
        return CORELY_E_TOO_LARGE;
    }
    out[0] = record->schema;
    out[1] = (uint8_t)(record->length & UINT8_MAX);
    out[2] = (uint8_t)(record->length >> BYTE_BITS);
    memcpy(&out[HEADER_BYTES], record->fields, record->length);
    size_t end = HEADER_BYTES + record->length;
    put_crc(&out[end], corely_crc32(out, end));
    *written = end + CRC_BYTES;
    return CORELY_OK;
}

corely_status_t corely_record_read(const uint8_t *in, size_t length,
                                   const corely_record_target_t *target)
{
    if ((in == NULL) || (target == NULL) || (target->fields == NULL))
    {
        return CORELY_E_INVALID;
    }
    if ((length < CORELY_RECORD_OVERHEAD) || (in[0] != target->schema))
    {
        return CORELY_E_NOT_FOUND;
    }
    size_t stored = (size_t)in[1] | ((size_t)in[2] << BYTE_BITS);
    if (stored > (length - CORELY_RECORD_OVERHEAD))
    {
        return CORELY_E_NOT_FOUND;
    }
    size_t end = HEADER_BYTES + stored;
    if (get_crc(&in[end]) != corely_crc32(in, end))
    {
        return CORELY_E_NOT_FOUND;
    }
    memcpy(target->fields, &in[HEADER_BYTES], (stored < target->length) ? stored : target->length);
    return CORELY_OK;
}
