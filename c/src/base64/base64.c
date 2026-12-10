#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/base64.h"
#include "corely/status.h"

#define INVALID 0xFFU
#define SIX_BITS 0x3FU

static const char pad_symbol = '=';
static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static uint8_t value_of(char symbol)
{
    if ((symbol >= 'A') && (symbol <= 'Z'))
    {
        return (uint8_t)(symbol - 'A');
    }
    if ((symbol >= 'a') && (symbol <= 'z'))
    {
        return (uint8_t)((symbol - 'a') + 26);
    }
    if ((symbol >= '0') && (symbol <= '9'))
    {
        return (uint8_t)((symbol - '0') + 52);
    }
    if (symbol == '+')
    {
        return 62U;
    }
    return (symbol == '/') ? 63U : INVALID;
}

static char symbol(uint32_t group, uint32_t shift, bool present)
{
    if (!present)
    {
        return pad_symbol;
    }
    return alphabet[(group >> shift) & SIX_BITS];
}

corely_status_t corely_base64_encode(char *out, size_t capacity, const uint8_t *data, size_t length,
                                     size_t *written)
{
    if ((out == NULL) || (written == NULL) || ((data == NULL) && (length > 0U)))
    {
        return CORELY_E_INVALID;
    }
    if ((length > ((SIZE_MAX / 4U) * 3U) - 2U) || (CORELY_BASE64_LENGTH(length) > capacity))
    {
        return CORELY_E_TOO_LARGE;
    }
    size_t at = 0U;
    for (size_t i = 0U; i < length; i += 3U)
    {
        size_t left = length - i;
        uint32_t group = (uint32_t)data[i] << 16U;
        group |= (left > 1U) ? ((uint32_t)data[i + 1U] << 8U) : 0U;
        group |= (left > 2U) ? (uint32_t)data[i + 2U] : 0U;
        out[at] = symbol(group, 18U, true);
        out[at + 1U] = symbol(group, 12U, true);
        out[at + 2U] = symbol(group, 6U, left > 1U);
        out[at + 3U] = symbol(group, 0U, left > 2U);
        at += 4U;
    }
    *written = at;
    return CORELY_OK;
}

static size_t padding(const char *text, size_t length)
{
    if (text[length - 1U] != pad_symbol)
    {
        return 0U;
    }
    return (text[length - 2U] == pad_symbol) ? 2U : 1U;
}

static bool decode_group(const char *text, size_t pad, uint32_t *group)
{
    uint32_t total = 0U;

    for (size_t i = 0U; i < 4U; i++)
    {
        uint8_t value = (i >= (4U - pad)) ? 0U : value_of(text[i]);
        if (value == INVALID)
        {
            return false;
        }
        total = (total << 6U) | value;
    }
    *group = total;
    return true;
}

corely_status_t corely_base64_decode(uint8_t *out, size_t capacity, const char *text, size_t length,
                                     size_t *written)
{
    if ((out == NULL) || (written == NULL) || ((text == NULL) && (length > 0U)))
    {
        return CORELY_E_INVALID;
    }
    if ((length % 4U) != 0U)
    {
        return CORELY_E_INVALID;
    }
    size_t pad = (length == 0U) ? 0U : padding(text, length);
    size_t size = ((length / 4U) * 3U) - pad;
    if (size > capacity)
    {
        return CORELY_E_TOO_LARGE;
    }
    for (size_t i = 0U; i < length; i += 4U)
    {
        bool last = (i + 4U) == length;
        uint32_t group = 0U;
        size_t at = (i / 4U) * 3U;
        if (!decode_group(&text[i], last ? pad : 0U, &group) ||
            (last && (((pad == 2U) && ((group & 0xFFFFU) != 0U)) ||
                      ((pad == 1U) && ((group & 0xFFU) != 0U)))))
        {
            return CORELY_E_INVALID;
        }
        out[at] = (uint8_t)(group >> 16U);
        if ((!last) || (pad < 2U))
        {
            out[at + 1U] = (uint8_t)((group >> 8U) & 0xFFU);
        }
        if ((!last) || (pad == 0U))
        {
            out[at + 2U] = (uint8_t)(group & 0xFFU);
        }
    }
    *written = size;
    return CORELY_OK;
}
