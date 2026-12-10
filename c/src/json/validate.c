#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/json.h"
#include "corely/status.h"

typedef enum
{
    WANT_VALUE,
    WANT_VALUE_OR_END,
    WANT_KEY,
    WANT_KEY_OR_END,
    WANT_COLON,
    WANT_COMMA_OR_END,
    DONE
} want_t;

typedef enum
{
    IN_ARRAY,
    IN_OBJECT
} container_t;

typedef struct
{
    const uint8_t *text;
    size_t length;
    size_t pos;
    want_t want;
    size_t depth;
    container_t stack[CORELY_JSON_MAX_DEPTH];
} validator_t;

static bool in_range(uint8_t value, uint8_t low, uint8_t high)
{
    return (value >= low) && (value <= high);
}

size_t corely_json_utf8_length(const uint8_t *text, size_t remaining)
{
    uint8_t low = 0x80U;
    uint8_t high = 0xBFU;
    size_t length;

    if (remaining == 0U)
    {
        return 0U;
    }
    uint8_t lead = text[0];
    if (lead < 0x80U)
    {
        return 1U;
    }
    if (in_range(lead, 0xC2U, 0xDFU))
    {
        length = 2U;
    }
    else if (in_range(lead, 0xE0U, 0xEFU))
    {
        length = 3U;
        low = (lead == 0xE0U) ? 0xA0U : 0x80U;
        high = (lead == 0xEDU) ? 0x9FU : 0xBFU;
    }
    else if (in_range(lead, 0xF0U, 0xF4U))
    {
        length = 4U;
        low = (lead == 0xF0U) ? 0x90U : 0x80U;
        high = (lead == 0xF4U) ? 0x8FU : 0xBFU;
    }
    else
    {
        return 0U;
    }
    if ((remaining < length) || !in_range(text[1], low, high))
    {
        return 0U;
    }
    for (size_t i = 2U; i < length; i++)
    {
        if (!in_range(text[i], 0x80U, 0xBFU))
        {
            return 0U;
        }
    }
    return length;
}

static bool is_digit(uint8_t ch)
{
    return in_range(ch, (uint8_t)'0', (uint8_t)'9');
}

static bool take(validator_t *v, char ch)
{
    if ((v->pos < v->length) && (v->text[v->pos] == (uint8_t)ch))
    {
        v->pos++;
        return true;
    }
    return false;
}

static bool take_digits(validator_t *v)
{
    size_t start = v->pos;

    while ((v->pos < v->length) && is_digit(v->text[v->pos]))
    {
        v->pos++;
    }
    return v->pos > start;
}

static bool check_number(validator_t *v)
{
    (void)take(v, '-');
    if (!take(v, '0'))
    {
        if ((v->pos >= v->length) || !in_range(v->text[v->pos], (uint8_t)'1', (uint8_t)'9'))
        {
            return false;
        }
        (void)take_digits(v);
    }
    if (take(v, '.') && !take_digits(v))
    {
        return false;
    }
    if (take(v, 'e') || take(v, 'E'))
    {
        if (!take(v, '+'))
        {
            (void)take(v, '-');
        }
        return take_digits(v);
    }
    return true;
}

static bool check_literal(validator_t *v, const char *literal, size_t length)
{
    if (((v->length - v->pos) < length) || (memcmp(&v->text[v->pos], literal, length) != 0))
    {
        return false;
    }
    v->pos += length;
    return true;
}

static bool take_hex4(validator_t *v, uint32_t *value)
{
    *value = 0U;
    if ((v->length - v->pos) < 4U)
    {
        return false;
    }
    for (size_t i = 0U; i < 4U; i++)
    {
        uint8_t ch = v->text[v->pos];
        uint32_t digit;

        if (is_digit(ch))
        {
            digit = (uint32_t)ch - (uint32_t)'0';
        }
        else if (in_range(ch, (uint8_t)'a', (uint8_t)'f'))
        {
            digit = (uint32_t)ch - (uint32_t)'a' + 10U;
        }
        else if (in_range(ch, (uint8_t)'A', (uint8_t)'F'))
        {
            digit = (uint32_t)ch - (uint32_t)'A' + 10U;
        }
        else
        {
            return false;
        }
        *value = (*value << 4U) | digit;
        v->pos++;
    }
    return true;
}

static bool check_unicode_escape(validator_t *v)
{
    uint32_t unit;
    uint32_t low;

    if (!take_hex4(v, &unit))
    {
        return false;
    }
    if ((unit >= 0xDC00U) && (unit <= 0xDFFFU))
    {
        return false;
    }
    if ((unit < 0xD800U) || (unit > 0xDBFFU))
    {
        return true;
    }
    if (!take(v, '\\') || !take(v, 'u') || !take_hex4(v, &low))
    {
        return false;
    }
    return (low >= 0xDC00U) && (low <= 0xDFFFU);
}

static bool check_escape(validator_t *v)
{
    if (v->pos >= v->length)
    {
        return false;
    }
    switch (v->text[v->pos])
    {
        case (uint8_t)'"':
        case (uint8_t)'\\':
        case (uint8_t)'/':
        case (uint8_t)'b':
        case (uint8_t)'f':
        case (uint8_t)'n':
        case (uint8_t)'r':
        case (uint8_t)'t':
            v->pos++;
            return true;
        case (uint8_t)'u':
            v->pos++;
            return check_unicode_escape(v);
        default:
            return false;
    }
}

static bool check_string(validator_t *v)
{
    if (!take(v, '"'))
    {
        return false;
    }
    while (v->pos < v->length)
    {
        uint8_t ch = v->text[v->pos];

        if (ch == (uint8_t)'"')
        {
            v->pos++;
            return true;
        }
        if (ch < 0x20U)
        {
            return false;
        }
        if (ch == (uint8_t)'\\')
        {
            v->pos++;
            if (!check_escape(v))
            {
                return false;
            }
            continue;
        }
        size_t length = corely_json_utf8_length(&v->text[v->pos], v->length - v->pos);
        if (length == 0U)
        {
            return false;
        }
        v->pos += length;
    }
    return false;
}

static void complete(validator_t *v)
{
    v->want = (v->depth == 0U) ? DONE : WANT_COMMA_OR_END;
}

static corely_status_t open_container(validator_t *v, container_t kind)
{
    if (v->depth == CORELY_JSON_MAX_DEPTH)
    {
        return CORELY_E_TOO_LARGE;
    }
    v->stack[v->depth] = kind;
    v->depth++;
    v->pos++;
    v->want = (kind == IN_OBJECT) ? WANT_KEY_OR_END : WANT_VALUE_OR_END;
    return CORELY_OK;
}

static corely_status_t close_container(validator_t *v, container_t kind)
{
    if ((v->depth == 0U) || (v->stack[v->depth - 1U] != kind))
    {
        return CORELY_E_INVALID;
    }
    v->depth--;
    v->pos++;
    complete(v);
    return CORELY_OK;
}

static corely_status_t scalar(validator_t *v)
{
    uint8_t ch = v->text[v->pos];
    bool good;

    if (ch == (uint8_t)'"')
    {
        good = check_string(v);
    }
    else if ((ch == (uint8_t)'-') || is_digit(ch))
    {
        good = check_number(v);
    }
    else if (ch == (uint8_t)'t')
    {
        good = check_literal(v, "true", 4U);
    }
    else if (ch == (uint8_t)'f')
    {
        good = check_literal(v, "false", 5U);
    }
    else if (ch == (uint8_t)'n')
    {
        good = check_literal(v, "null", 4U);
    }
    else
    {
        good = false;
    }
    if (!good)
    {
        return CORELY_E_INVALID;
    }
    complete(v);
    return CORELY_OK;
}

static corely_status_t value(validator_t *v)
{
    uint8_t ch = v->text[v->pos];

    if (ch == (uint8_t)'{')
    {
        return open_container(v, IN_OBJECT);
    }
    if (ch == (uint8_t)'[')
    {
        return open_container(v, IN_ARRAY);
    }
    return scalar(v);
}

static corely_status_t key(validator_t *v)
{
    if (!check_string(v))
    {
        return CORELY_E_INVALID;
    }
    v->want = WANT_COLON;
    return CORELY_OK;
}

static corely_status_t after_value(validator_t *v)
{
    uint8_t ch = v->text[v->pos];

    if (ch == (uint8_t)',')
    {
        v->pos++;
        v->want = (v->stack[v->depth - 1U] == IN_OBJECT) ? WANT_KEY : WANT_VALUE;
        return CORELY_OK;
    }
    if (ch == (uint8_t)'}')
    {
        return close_container(v, IN_OBJECT);
    }
    if (ch == (uint8_t)']')
    {
        return close_container(v, IN_ARRAY);
    }
    return CORELY_E_INVALID;
}

static corely_status_t step(validator_t *v)
{
    uint8_t ch = v->text[v->pos];

    switch (v->want)
    {
        case WANT_VALUE:
            return value(v);
        case WANT_VALUE_OR_END:
            return (ch == (uint8_t)']') ? close_container(v, IN_ARRAY) : value(v);
        case WANT_KEY:
            return key(v);
        case WANT_KEY_OR_END:
            return (ch == (uint8_t)'}') ? close_container(v, IN_OBJECT) : key(v);
        case WANT_COLON:
            v->want = WANT_VALUE;
            return take(v, ':') ? CORELY_OK : CORELY_E_INVALID;
        case WANT_COMMA_OR_END:
            return after_value(v);
        case DONE:
        default:
            return CORELY_E_INVALID;
    }
}

static void skip_space(validator_t *v)
{
    while (v->pos < v->length)
    {
        uint8_t ch = v->text[v->pos];

        if ((ch != (uint8_t)' ') && (ch != (uint8_t)'\t') && (ch != (uint8_t)'\n') &&
            (ch != (uint8_t)'\r'))
        {
            return;
        }
        v->pos++;
    }
}

corely_status_t corely_json_validate(const char *text, size_t length)
{
    validator_t v;

    if ((text == NULL) || (length == 0U))
    {
        return CORELY_E_INVALID;
    }
    if (length > CORELY_JSON_MAX_TEXT)
    {
        return CORELY_E_TOO_LARGE;
    }
    v.text = (const uint8_t *)text;
    v.length = length;
    v.pos = 0U;
    v.want = WANT_VALUE;
    v.depth = 0U;
    for (;;)
    {
        skip_space(&v);
        if (v.pos == v.length)
        {
            break;
        }
        corely_status_t status = step(&v);
        if (status != CORELY_OK)
        {
            return status;
        }
    }
    return (v.want == DONE) ? CORELY_OK : CORELY_E_INVALID;
}
