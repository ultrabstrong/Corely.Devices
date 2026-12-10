#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/json.h"
#include "corely/status.h"

#define NUMBER_CHARS 22U
#define MILLI 1000U

typedef struct
{
    char text[NUMBER_CHARS];
    size_t first;
} digits_t;

static uint32_t level_bit(const corely_json_writer_t *writer)
{
    return (uint32_t)1U << (writer->depth - 1U);
}

static bool in_object(const corely_json_writer_t *writer)
{
    return (writer->depth > 0U) && ((writer->in_object & level_bit(writer)) != 0U);
}

static bool has_item(const corely_json_writer_t *writer)
{
    return (writer->depth > 0U) && ((writer->has_item & level_bit(writer)) != 0U);
}

static corely_status_t fail(corely_json_writer_t *writer, corely_status_t status)
{
    if (writer->status == CORELY_OK)
    {
        writer->status = status;
    }
    return writer->status;
}

static corely_status_t put(corely_json_writer_t *writer, const char *text, size_t length)
{
    if (writer->status != CORELY_OK)
    {
        return writer->status;
    }
    if (length > (writer->capacity - writer->length))
    {
        return fail(writer, CORELY_E_TOO_LARGE);
    }
    memcpy(&writer->out[writer->length], text, length);
    writer->length += length;
    return CORELY_OK;
}

static corely_status_t begin_value(corely_json_writer_t *writer)
{
    if (writer->status != CORELY_OK)
    {
        return writer->status;
    }
    if (writer->done || (in_object(writer) && !writer->after_key))
    {
        return fail(writer, CORELY_E_STATE);
    }
    writer->after_key = false;
    if (!in_object(writer) && has_item(writer))
    {
        return put(writer, ",", 1U);
    }
    return CORELY_OK;
}

static void end_value(corely_json_writer_t *writer)
{
    if (writer->depth == 0U)
    {
        writer->done = true;
    }
    else
    {
        writer->has_item |= level_bit(writer);
    }
}

void corely_json_writer_init(corely_json_writer_t *writer, char *out, size_t capacity)
{
    writer->out = out;
    writer->capacity = (out == NULL) ? 0U : capacity;
    writer->length = 0U;
    writer->depth = 0U;
    writer->has_item = 0U;
    writer->in_object = 0U;
    writer->after_key = false;
    writer->done = false;
    writer->status = CORELY_OK;
}

static corely_status_t begin(corely_json_writer_t *writer, bool object)
{
    corely_status_t status = begin_value(writer);

    if (status != CORELY_OK)
    {
        return status;
    }
    if (writer->depth == CORELY_JSON_MAX_DEPTH)
    {
        return fail(writer, CORELY_E_TOO_LARGE);
    }
    status = put(writer, object ? "{" : "[", 1U);
    if (status != CORELY_OK)
    {
        return status;
    }
    writer->depth++;
    writer->has_item &= ~level_bit(writer);
    if (object)
    {
        writer->in_object |= level_bit(writer);
    }
    else
    {
        writer->in_object &= ~level_bit(writer);
    }
    return CORELY_OK;
}

static corely_status_t end(corely_json_writer_t *writer, bool object)
{
    if (writer->status != CORELY_OK)
    {
        return writer->status;
    }
    if ((writer->depth == 0U) || (in_object(writer) != object) || writer->after_key)
    {
        return fail(writer, CORELY_E_STATE);
    }
    corely_status_t status = put(writer, object ? "}" : "]", 1U);
    if (status != CORELY_OK)
    {
        return status;
    }
    writer->depth--;
    end_value(writer);
    return CORELY_OK;
}

corely_status_t corely_json_begin_object(corely_json_writer_t *writer)
{
    return begin(writer, true);
}

corely_status_t corely_json_end_object(corely_json_writer_t *writer)
{
    return end(writer, true);
}

corely_status_t corely_json_begin_array(corely_json_writer_t *writer)
{
    return begin(writer, false);
}

corely_status_t corely_json_end_array(corely_json_writer_t *writer)
{
    return end(writer, false);
}

static const char *short_escape(uint8_t ch)
{
    switch (ch)
    {
        case (uint8_t)'"':
            return "\\\"";
        case (uint8_t)'\\':
            return "\\\\";
        case (uint8_t)'\b':
            return "\\b";
        case (uint8_t)'\f':
            return "\\f";
        case (uint8_t)'\n':
            return "\\n";
        case (uint8_t)'\r':
            return "\\r";
        case (uint8_t)'\t':
            return "\\t";
        default:
            return NULL;
    }
}

static corely_status_t put_escaped(corely_json_writer_t *writer, uint8_t ch)
{
    static const char hex[] = "0123456789abcdef";
    const char *escape = short_escape(ch);

    if (escape != NULL)
    {
        return put(writer, escape, 2U);
    }
    char control[6] = {'\\', 'u', '0', '0', hex[ch >> 4U], hex[ch & 0x0FU]};
    return put(writer, control, sizeof(control));
}

static corely_status_t put_string(corely_json_writer_t *writer, const char *text, size_t length)
{
    const uint8_t *bytes = (const uint8_t *)text;
    size_t pos = 0U;
    corely_status_t status = put(writer, "\"", 1U);

    while ((status == CORELY_OK) && (pos < length))
    {
        uint8_t ch = bytes[pos];

        if ((ch < 0x20U) || (ch == (uint8_t)'"') || (ch == (uint8_t)'\\'))
        {
            status = put_escaped(writer, ch);
            pos++;
            continue;
        }
        size_t size = corely_json_utf8_length(&bytes[pos], length - pos);
        if (size == 0U)
        {
            return fail(writer, CORELY_E_INVALID);
        }
        status = put(writer, &text[pos], size);
        pos += size;
    }
    return (status == CORELY_OK) ? put(writer, "\"", 1U) : status;
}

corely_status_t corely_json_key(corely_json_writer_t *writer, const char *name, size_t length)
{
    if (writer->status != CORELY_OK)
    {
        return writer->status;
    }
    if (!in_object(writer) || writer->after_key || ((name == NULL) && (length > 0U)))
    {
        return fail(writer, CORELY_E_STATE);
    }
    corely_status_t status = has_item(writer) ? put(writer, ",", 1U) : CORELY_OK;
    if (status == CORELY_OK)
    {
        status = put_string(writer, name, length);
    }
    if (status == CORELY_OK)
    {
        status = put(writer, ":", 1U);
    }
    writer->has_item |= level_bit(writer);
    writer->after_key = true;
    return status;
}

corely_status_t corely_json_string(corely_json_writer_t *writer, const char *value, size_t length)
{
    if ((value == NULL) && (length > 0U))
    {
        return fail(writer, CORELY_E_INVALID);
    }
    corely_status_t status = begin_value(writer);
    if (status == CORELY_OK)
    {
        status = put_string(writer, value, length);
    }
    if (status == CORELY_OK)
    {
        end_value(writer);
    }
    return status;
}

static void prepend(digits_t *digits, uint64_t value)
{
    do
    {
        digits->first--;
        digits->text[digits->first] = (char)('0' + (char)(value % 10U));
        value /= 10U;
    } while (value > 0U);
}

static corely_status_t put_number(corely_json_writer_t *writer, bool negative, const char *digits,
                                  size_t length)
{
    corely_status_t status = begin_value(writer);

    if ((status == CORELY_OK) && negative)
    {
        status = put(writer, "-", 1U);
    }
    if (status == CORELY_OK)
    {
        status = put(writer, digits, length);
    }
    if (status == CORELY_OK)
    {
        end_value(writer);
    }
    return status;
}

static uint64_t magnitude_of(int64_t value)
{
    return (value < 0) ? (0U - (uint64_t)value) : (uint64_t)value;
}

corely_status_t corely_json_int(corely_json_writer_t *writer, int64_t value)
{
    digits_t digits = {.first = NUMBER_CHARS};

    prepend(&digits, magnitude_of(value));
    return put_number(writer, value < 0, &digits.text[digits.first], NUMBER_CHARS - digits.first);
}

corely_status_t corely_json_milli(corely_json_writer_t *writer, int64_t thousandths)
{
    digits_t digits = {.first = NUMBER_CHARS};
    uint64_t magnitude = magnitude_of(thousandths);
    size_t stop = NUMBER_CHARS;

    prepend(&digits, (magnitude % MILLI) + MILLI);
    digits.text[digits.first] = '.';
    prepend(&digits, magnitude / MILLI);
    while (digits.text[stop - 1U] == '0')
    {
        stop--;
    }
    stop -= (digits.text[stop - 1U] == '.') ? 1U : 0U;
    return put_number(writer, thousandths < 0, &digits.text[digits.first], stop - digits.first);
}

static corely_status_t literal(corely_json_writer_t *writer, const char *text, size_t length)
{
    corely_status_t status = begin_value(writer);

    if (status == CORELY_OK)
    {
        status = put(writer, text, length);
    }
    if (status == CORELY_OK)
    {
        end_value(writer);
    }
    return status;
}

corely_status_t corely_json_bool(corely_json_writer_t *writer, bool value)
{
    return value ? literal(writer, "true", 4U) : literal(writer, "false", 5U);
}

corely_status_t corely_json_null(corely_json_writer_t *writer)
{
    return literal(writer, "null", 4U);
}

corely_status_t corely_json_writer_finish(corely_json_writer_t *writer, size_t *length)
{
    if (writer->status != CORELY_OK)
    {
        return writer->status;
    }
    if (!writer->done)
    {
        return fail(writer, CORELY_E_STATE);
    }
    *length = writer->length;
    return CORELY_OK;
}
