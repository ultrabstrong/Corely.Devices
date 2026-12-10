#include "corely/crc.h"

#include <stddef.h>
#include <stdint.h>

#define BITS 8U
#define CRC16_POLYNOMIAL 0x1021U
#define CRC16_TOP 0x8000U
#define CRC32_POLYNOMIAL 0xEDB88320U

uint16_t corely_crc16(const uint8_t *data, size_t length)
{
    uint16_t crc = UINT16_MAX;

    for (size_t i = 0U; i < length; i++)
    {
        crc = (uint16_t)(crc ^ (uint16_t)((uint32_t)data[i] << BITS));
        for (unsigned bit = 0U; bit < BITS; bit++)
        {
            uint32_t shifted = (uint32_t)crc << 1U;
            crc = (uint16_t)(((crc & CRC16_TOP) != 0U) ? (shifted ^ CRC16_POLYNOMIAL) : shifted);
        }
    }
    return crc;
}

uint32_t corely_crc32(const uint8_t *data, size_t length)
{
    uint32_t crc = UINT32_MAX;

    for (size_t i = 0U; i < length; i++)
    {
        crc ^= data[i];
        for (unsigned bit = 0U; bit < BITS; bit++)
        {
            crc = ((crc & 1U) != 0U) ? ((crc >> 1U) ^ CRC32_POLYNOMIAL) : (crc >> 1U);
        }
    }
    return ~crc;
}
