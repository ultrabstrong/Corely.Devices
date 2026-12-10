#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/json.h"
#include "corely/status.h"
#include "jsmn.h"

#define UTF8_MAX 4U
#define MILLI_DIGITS 3
#define EXPONENT_MOST 10000
#define DIGITS_MOST 100000000000000000U
#define HALF 5U

typedef struct
{
    uint64_t digits;
    int32_t shift;
} decimal_t;

static size_t token_start(const corely_json_doc_t *doc, size_t index)
{
    return (size_t)doc->tokens[index].start;
}

static size_t token_end(const corely_json_doc_t *doc, size_t index)
{
    return (size_t)doc->tokens[index].end;
}

corely_status_t corely_json_parse(corely_json_doc_t *doc, const char *text, size_t length,
                                  corely_json_token_t *tokens, size_t capacity)
{
    jsmn_parser parser;

    if ((doc == NULL) || (tokens == NULL) || (capacity == 0U))
    {
        return CORELY_E_INVALID;
    }
    doc->count = 0U;
    corely_status_t status = corely_json_validate(text, length);
    if (status != CORELY_OK)
    {
        return status;
    }
    if (capacity > (size_t)UINT_MAX)
    {
        capacity = (size_t)UINT_MAX;
    }
    jsmn_init(&parser);
    int found = jsmn_parse(&parser, text, length, tokens, (unsigned int)capacity);
    if (found == (int)JSMN_ERROR_NOMEM)
    {
        return CORELY_E_TOO_LARGE;
    }
    if (found <= 0)
    {
        return CORELY_E_INVALID;
    }
    doc->text = text;
    doc->length = length;
    doc->tokens = tokens;
    doc->count = (size_t)found;
    return CORELY_OK;
}

corely_json_type_t corely_json_type(const corely_json_doc_t *doc, size_t index)
{
    if (index >= doc->count)
    {
        return CORELY_JSON_NULL;
    }
    switch (doc->tokens[index].type)
    {
        case JSMN_OBJECT:
            return CORELY_JSON_OBJECT;
        case JSMN_ARRAY:
            return CORELY_JSON_ARRAY;
        case JSMN_STRING:
            return CORELY_JSON_STRING;
        case JSMN_PRIMITIVE:
        case JSMN_UNDEFINED:
        default:
            break;
    }
    switch (doc->text[token_start(doc, index)])
    {
        case 't':
            return CORELY_JSON_TRUE;
        case 'f':
            return CORELY_JSON_FALSE;
        case 'n':
            return CORELY_JSON_NULL;
        default:
            return CORELY_JSON_NUMBER;
    }
}

size_t corely_json_size(const corely_json_doc_t *doc, size_t index)
{
    if (index >= doc->count)
    {
        return 0U;
    }
    return (size_t)doc->tokens[index].size;
}

size_t corely_json_skip(const corely_json_doc_t *doc, size_t index)
{
    if (index >= doc->count)
    {
        return doc->count;
    }
    size_t end = token_end(doc, index);
    size_t next = index + 1U;

    while ((next < doc->count) && (token_start(doc, next) < end))
    {
        next++;
    }
    return next;
}

corely_status_t corely_json_member(const corely_json_doc_t *doc, size_t object, size_t n,
                                   corely_json_pair_t *pair)
{
    if ((corely_json_type(doc, object) != CORELY_JSON_OBJECT) ||
        (n >= corely_json_size(doc, object)))
    {
        return CORELY_E_NOT_FOUND;
    }
    size_t at = object + 1U;

    for (size_t i = 0U; i < n; i++)
    {
        at = corely_json_skip(doc, at + 1U);
    }
    pair->key = at;
    pair->value = at + 1U;
    return CORELY_OK;
}

corely_status_t corely_json_item(const corely_json_doc_t *doc, size_t array, size_t n, size_t *item)
{
    if ((corely_json_type(doc, array) != CORELY_JSON_ARRAY) || (n >= corely_json_size(doc, array)))
    {
        return CORELY_E_NOT_FOUND;
    }
    size_t at = array + 1U;

    for (size_t i = 0U; i < n; i++)
    {
        at = corely_json_skip(doc, at);
    }
    *item = at;
    return CORELY_OK;
}

static uint32_t read_hex4(const char *text)
{
    uint32_t value = 0U;

    for (size_t i = 0U; i < 4U; i++)
    {
        uint32_t ch = (uint32_t)(uint8_t)text[i];
        uint32_t digit;

        if (ch <= (uint32_t)'9')
        {
            digit = ch - (uint32_t)'0';
        }
        else if (ch <= (uint32_t)'F')
        {
            digit = ch - (uint32_t)'A' + 10U;
        }
        else
        {
            digit = ch - (uint32_t)'a' + 10U;
        }
        value = (value << 4U) | digit;
    }
    return value;
}

static size_t encode_utf8(uint32_t point, uint8_t out[UTF8_MAX])
{
    if (point < 0x80U)
    {
        out[0] = (uint8_t)point;
        return 1U;
    }
    if (point < 0x800U)
    {
        out[0] = (uint8_t)(0xC0U | (point >> 6U));
        out[1] = (uint8_t)(0x80U | (point & 0x3FU));
        return 2U;
    }
    if (point < 0x10000U)
    {
        out[0] = (uint8_t)(0xE0U | (point >> 12U));
        out[1] = (uint8_t)(0x80U | ((point >> 6U) & 0x3FU));
        out[2] = (uint8_t)(0x80U | (point & 0x3FU));
        return 3U;
    }
    out[0] = (uint8_t)(0xF0U | (point >> 18U));
    out[1] = (uint8_t)(0x80U | ((point >> 12U) & 0x3FU));
    out[2] = (uint8_t)(0x80U | ((point >> 6U) & 0x3FU));
    out[3] = (uint8_t)(0x80U | (point & 0x3FU));
    return 4U;
}

static size_t decode_unicode(const char *text, size_t *pos, uint8_t out[UTF8_MAX])
{
    uint32_t point = read_hex4(&text[*pos]);

    *pos += 4U;
    if ((point >= 0xD800U) && (point <= 0xDBFFU))
    {
        uint32_t low = read_hex4(&text[*pos + 2U]);

        *pos += 6U;
        point = 0x10000U + ((point - 0xD800U) << 10U) + (low - 0xDC00U);
    }
    return encode_utf8(point, out);
}

static size_t decode_next(const char *text, size_t *pos, uint8_t out[UTF8_MAX])
{
    char ch = text[*pos];

    *pos += 1U;
    if (ch != '\\')
    {
        out[0] = (uint8_t)ch;
        return 1U;
    }
    ch = text[*pos];
    *pos += 1U;
    switch (ch)
    {
        case 'b':
            out[0] = (uint8_t)'\b';
            return 1U;
        case 'f':
            out[0] = (uint8_t)'\f';
            return 1U;
        case 'n':
            out[0] = (uint8_t)'\n';
            return 1U;
        case 'r':
            out[0] = (uint8_t)'\r';
            return 1U;
        case 't':
            out[0] = (uint8_t)'\t';
            return 1U;
        case 'u':
            return decode_unicode(text, pos, out);
        default:
            out[0] = (uint8_t)ch;
            return 1U;
    }
}

corely_status_t corely_json_get_string(const corely_json_doc_t *doc, size_t index, char *out,
                                       size_t capacity, size_t *length)
{
    if (corely_json_type(doc, index) != CORELY_JSON_STRING)
    {
        return CORELY_E_INVALID;
    }
    size_t pos = token_start(doc, index);
    size_t end = token_end(doc, index);
    size_t written = 0U;
    uint8_t piece[UTF8_MAX];

    while (pos < end)
    {
        size_t size = decode_next(doc->text, &pos, piece);
        if (size > (capacity - written))
        {
            return CORELY_E_TOO_LARGE;
        }
        memcpy(&out[written], piece, size);
        written += size;
    }
    *length = written;
    return CORELY_OK;
}

static bool key_equals(const corely_json_doc_t *doc, size_t index, const char *name,
                       size_t name_length)
{
    size_t pos = token_start(doc, index);
    size_t end = token_end(doc, index);
    size_t matched = 0U;
    uint8_t piece[UTF8_MAX];

    while (pos < end)
    {
        size_t size = decode_next(doc->text, &pos, piece);
        if ((size > (name_length - matched)) || (memcmp(&name[matched], piece, size) != 0))
        {
            return false;
        }
        matched += size;
    }
    return matched == name_length;
}

corely_status_t corely_json_find(const corely_json_doc_t *doc, size_t object, const char *name,
                                 size_t name_length, size_t *value)
{
    corely_json_pair_t pair;

    for (size_t n = 0U; corely_json_member(doc, object, n, &pair) == CORELY_OK; n++)
    {
        if (key_equals(doc, pair.key, name, name_length))
        {
            *value = pair.value;
            return CORELY_OK;
        }
    }
    return CORELY_E_NOT_FOUND;
}

corely_status_t corely_json_get_int64(const corely_json_doc_t *doc, size_t index, int64_t *value)
{
    if (corely_json_type(doc, index) != CORELY_JSON_NUMBER)
    {
        return CORELY_E_INVALID;
    }
    size_t pos = token_start(doc, index);
    size_t end = token_end(doc, index);
    bool negative = doc->text[pos] == '-';
    uint64_t limit = negative ? ((uint64_t)INT64_MAX + 1U) : (uint64_t)INT64_MAX;
    uint64_t magnitude = 0U;

    pos += negative ? 1U : 0U;
    for (; pos < end; pos++)
    {
        char ch = doc->text[pos];
        if ((ch < '0') || (ch > '9'))
        {
            return CORELY_E_INVALID;
        }
        uint64_t digit = (uint64_t)(uint8_t)ch - (uint64_t)'0';
        if (magnitude > ((limit - digit) / 10U))
        {
            return CORELY_E_TOO_LARGE;
        }
        magnitude = (magnitude * 10U) + digit;
    }
    if (negative)
    {
        *value = (magnitude == ((uint64_t)INT64_MAX + 1U)) ? INT64_MIN : -(int64_t)magnitude;
    }
    else
    {
        *value = (int64_t)magnitude;
    }
    return CORELY_OK;
}

static bool is_digit(char ch)
{
    return (ch >= '0') && (ch <= '9');
}

static int32_t read_exponent(const char *text, size_t pos, size_t end)
{
    int32_t exponent = 0;
    bool negative = false;

    if ((pos < end) && ((text[pos] == '-') || (text[pos] == '+')))
    {
        negative = text[pos] == '-';
        pos++;
    }
    for (; (pos < end) && (exponent < EXPONENT_MOST); pos++)
    {
        exponent = (exponent * 10) + (text[pos] - '0');
    }
    return negative ? -exponent : exponent;
}

static decimal_t read_decimal(const char *text, size_t pos, size_t end)
{
    decimal_t number = {0U, MILLI_DIGITS};
    bool fraction = false;

    for (; (pos < end) && (is_digit(text[pos]) || (text[pos] == '.')); pos++)
    {
        if (text[pos] == '.')
        {
            fraction = true;
            continue;
        }
        bool kept = number.digits < DIGITS_MOST;
        if (kept)
        {
            number.digits = (number.digits * 10U) + ((uint64_t)(uint8_t)text[pos] - (uint64_t)'0');
        }
        if (kept && fraction)
        {
            number.shift--;
        }
        if ((!kept) && (!fraction))
        {
            number.shift++;
        }
    }
    if (pos < end)
    {
        number.shift += read_exponent(text, pos + 1U, end);
    }
    return number;
}

static corely_status_t shift_decimal(const decimal_t *number, uint64_t *value)
{
    int32_t shift = number->shift;
    uint64_t dropped = 0U;

    *value = number->digits;
    while ((shift > 0) && (*value > 0U))
    {
        if (*value > ((uint64_t)INT64_MAX / 10U))
        {
            return CORELY_E_TOO_LARGE;
        }
        *value *= 10U;
        shift--;
    }
    while ((shift < 0) && ((*value > 0U) || (dropped > 0U)))
    {
        dropped = *value % 10U;
        *value /= 10U;
        shift++;
    }
    *value += (dropped >= HALF) ? 1U : 0U;
    return CORELY_OK;
}

corely_status_t corely_json_get_milli(const corely_json_doc_t *doc, size_t index,
                                      int64_t *thousandths)
{
    uint64_t value = 0U;

    if (corely_json_type(doc, index) != CORELY_JSON_NUMBER)
    {
        return CORELY_E_INVALID;
    }
    size_t pos = token_start(doc, index);
    bool negative = doc->text[pos] == '-';
    decimal_t number = read_decimal(doc->text, pos + (negative ? 1U : 0U), token_end(doc, index));
    corely_status_t status = shift_decimal(&number, &value);
    if (status == CORELY_OK)
    {
        *thousandths = negative ? -(int64_t)value : (int64_t)value;
    }
    return status;
}

corely_status_t corely_json_get_bool(const corely_json_doc_t *doc, size_t index, bool *value)
{
    corely_json_type_t type = corely_json_type(doc, index);

    if ((type != CORELY_JSON_TRUE) && (type != CORELY_JSON_FALSE))
    {
        return CORELY_E_INVALID;
    }
    *value = type == CORELY_JSON_TRUE;
    return CORELY_OK;
}
