#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/http.h"
#include "corely/port/https.h"
#include "corely/status.h"

#define VERSION_LENGTH 7U
#define CODE_AT 9U
#define CODE_END 12U
#define CODE_MIN 100U
#define CODE_MAX 599U
#define FIRST_FINAL 200U
#define SWITCHING 101U
#define NO_CONTENT 204U
#define NOT_MODIFIED 304U

typedef enum
{
    DECIMAL_BASE = 10,
    HEX_BASE = 16
} base_t;

static uint8_t lower(char symbol)
{
    uint8_t code = (uint8_t)symbol;

    return ((code >= 'A') && (code <= 'Z')) ? (uint8_t)(code + ('a' - 'A')) : code;
}

static bool is_same(const char *text, size_t length, const char *name)
{
    size_t at = 0U;

    while ((at < length) && (name[at] != '\0') && (lower(text[at]) == lower(name[at])))
    {
        at++;
    }
    return (at == length) && (name[at] == '\0');
}

static bool is_space(char symbol)
{
    return (symbol == ' ') || (symbol == '\t');
}

static bool read_number(base_t base, const char *text, size_t length, size_t *value)
{
    size_t total = 0U;

    for (size_t i = 0U; i < length; i++)
    {
        size_t digit = (size_t)base;
        uint8_t symbol = lower(text[i]);

        if ((symbol >= '0') && (symbol <= '9'))
        {
            digit = (size_t)(symbol - '0');
        }
        else if ((symbol >= 'a') && (symbol <= 'f'))
        {
            digit = (size_t)(symbol - 'a') + (size_t)DECIMAL_BASE;
        }
        else
        {
        }
        if ((digit >= (size_t)base) || (total > ((SIZE_MAX - digit) / (size_t)base)))
        {
            return false;
        }
        total = (total * (size_t)base) + digit;
    }
    *value = total;
    return length > 0U;
}

static corely_status_t read_status_line(corely_http_reader_t *reader)
{
    const char *line = reader->line;
    size_t code = 0U;

    if ((reader->line_length < CODE_END) || (memcmp(line, "HTTP/1.", VERSION_LENGTH) != 0) ||
        (line[CODE_AT - 1U] != ' ') ||
        ((reader->line_length > CODE_END) && (line[CODE_END] != ' ')) ||
        !read_number(DECIMAL_BASE, &line[CODE_AT], CODE_END - CODE_AT, &code) ||
        (code < CODE_MIN) || (code > CODE_MAX) || (code == SWITCHING))
    {
        return CORELY_E_INVALID;
    }
    reader->code = (uint16_t)code;
    reader->sized = false;
    reader->chunked = false;
    reader->left = 0U;
    reader->state = CORELY_HTTP_HEADERS;
    return CORELY_OK;
}

static void keep_wanted(const corely_http_reader_t *reader, size_t name_length, const char *value,
                        size_t length)
{
    for (size_t i = 0U; i < reader->request->wanted_count; i++)
    {
        const corely_https_wanted_t *wanted = &reader->request->wanted[i];
        if (is_same(reader->line, name_length, wanted->name) && (length < wanted->capacity))
        {
            memcpy(wanted->out, value, length);
            wanted->out[length] = '\0';
        }
    }
}

static corely_status_t read_length(corely_http_reader_t *reader, const char *value, size_t length)
{
    size_t size = 0U;

    if (!read_number(DECIMAL_BASE, value, length, &size) ||
        (reader->sized && (size != reader->left)))
    {
        return CORELY_E_INVALID;
    }
    reader->sized = true;
    reader->left = size;
    return CORELY_OK;
}

static corely_status_t read_header(corely_http_reader_t *reader)
{
    const char *line = reader->line;
    const char *colon = (const char *)memchr(line, ':', reader->line_length);

    if ((colon == NULL) || (colon == line) || is_space(line[0]))
    {
        return CORELY_E_INVALID;
    }
    size_t name_length = (size_t)(colon - line);
    const char *value = &colon[1];
    size_t length = reader->line_length - name_length - 1U;
    while ((length > 0U) && is_space(value[0]))
    {
        value++;
        length--;
    }
    while ((length > 0U) && is_space(value[length - 1U]))
    {
        length--;
    }
    bool is_length = is_same(line, name_length, "content-length");
    bool is_coding = is_same(line, name_length, "transfer-encoding");
    if (is_space(colon[-1]) || (reader->line_cut && (is_length || is_coding)))
    {
        return CORELY_E_INVALID;
    }
    if (is_length)
    {
        return read_length(reader, value, length);
    }
    if (is_coding)
    {
        bool first = !reader->chunked;
        reader->chunked = true;
        return (first && is_same(value, length, "chunked")) ? CORELY_OK : CORELY_E_INVALID;
    }
    if (!reader->line_cut)
    {
        keep_wanted(reader, name_length, value, length);
    }
    return CORELY_OK;
}

static corely_status_t end_headers(corely_http_reader_t *reader)
{
    if (reader->sized && reader->chunked)
    {
        return CORELY_E_INVALID;
    }
    if (reader->code < FIRST_FINAL)
    {
        reader->state = CORELY_HTTP_STATUS_LINE;
    }
    else if ((reader->code == NO_CONTENT) || (reader->code == NOT_MODIFIED) || reader->no_body)
    {
        reader->state = CORELY_HTTP_DONE;
    }
    else if (reader->chunked)
    {
        reader->state = CORELY_HTTP_CHUNK_SIZE;
    }
    else if (reader->sized)
    {
        reader->state = (reader->left > 0U) ? CORELY_HTTP_BODY_SIZED : CORELY_HTTP_DONE;
    }
    else
    {
        reader->state = CORELY_HTTP_BODY_TO_CLOSE;
    }
    return CORELY_OK;
}

static corely_status_t read_chunk_size(corely_http_reader_t *reader)
{
    size_t length = 0U;

    while ((length < reader->line_length) && (reader->line[length] != ';') &&
           !is_space(reader->line[length]))
    {
        length++;
    }
    if (!read_number(HEX_BASE, reader->line, length, &reader->left))
    {
        return CORELY_E_INVALID;
    }
    reader->state = (reader->left > 0U) ? CORELY_HTTP_CHUNK_DATA : CORELY_HTTP_TRAILERS;
    return CORELY_OK;
}

static corely_status_t end_chunk(corely_http_reader_t *reader)
{
    reader->state = CORELY_HTTP_CHUNK_SIZE;
    return (reader->line_length == 0U) ? CORELY_OK : CORELY_E_INVALID;
}

static corely_status_t end_line(corely_http_reader_t *reader)
{
    corely_status_t status = CORELY_OK;
    bool empty = reader->line_length == 0U;

    if (reader->state == CORELY_HTTP_STATUS_LINE)
    {
        status = read_status_line(reader);
    }
    else if (reader->state == CORELY_HTTP_HEADERS)
    {
        status = empty ? end_headers(reader) : read_header(reader);
    }
    else if (reader->state == CORELY_HTTP_CHUNK_SIZE)
    {
        status = read_chunk_size(reader);
    }
    else if (reader->state == CORELY_HTTP_CHUNK_END)
    {
        status = end_chunk(reader);
    }
    else if (empty)
    {
        reader->state = CORELY_HTTP_DONE;
    }
    else
    {
    }
    reader->line_length = 0U;
    reader->line_cut = false;
    reader->head_bytes = (reader->state == CORELY_HTTP_CHUNK_DATA) ? 0U : reader->head_bytes;
    return status;
}

static corely_status_t take_symbol(corely_http_reader_t *reader, char symbol)
{
    reader->head_bytes++;
    if (reader->head_bytes > CORELY_HTTP_HEAD_MAX)
    {
        return CORELY_E_TOO_LARGE;
    }
    if (symbol == '\n')
    {
        if ((reader->line_length > 0U) && (reader->line[reader->line_length - 1U] == '\r'))
        {
            reader->line_length--;
        }
        return end_line(reader);
    }
    if (reader->line_length < CORELY_HTTP_LINE_MAX)
    {
        reader->line[reader->line_length] = symbol;
        reader->line_length++;
    }
    else
    {
        reader->line_cut = true;
    }
    return CORELY_OK;
}

static corely_status_t give(corely_http_reader_t *reader, const uint8_t *data, size_t length)
{
    const corely_https_request_t *request = reader->request;

    if (request->sink != NULL)
    {
        reader->length += length;
        return request->sink(request->context, data, length);
    }
    if (length > (request->capacity - reader->length))
    {
        return CORELY_E_TOO_LARGE;
    }
    memcpy(&request->out[reader->length], data, length);
    reader->length += length;
    return CORELY_OK;
}

static size_t take_body(corely_http_reader_t *reader, const uint8_t *data, size_t length)
{
    size_t take = length;

    if (reader->state != CORELY_HTTP_BODY_TO_CLOSE)
    {
        take = (length < reader->left) ? length : reader->left;
        reader->left -= take;
    }
    reader->status = give(reader, data, take);
    if ((reader->state == CORELY_HTTP_BODY_SIZED) && (reader->left == 0U))
    {
        reader->state = CORELY_HTTP_DONE;
    }
    if ((reader->state == CORELY_HTTP_CHUNK_DATA) && (reader->left == 0U))
    {
        reader->state = CORELY_HTTP_CHUNK_END;
    }
    return take;
}

void corely_http_reader_start(corely_http_reader_t *reader, const corely_https_request_t *request)
{
    memset(reader, 0, sizeof(*reader));
    reader->request = request;
    reader->no_body = is_same("HEAD", sizeof("HEAD") - 1U, request->method);
    for (size_t i = 0U; i < request->wanted_count; i++)
    {
        request->wanted[i].out[0] = '\0';
    }
}

corely_status_t corely_http_reader_feed(corely_http_reader_t *reader, const uint8_t *data,
                                        size_t length)
{
    size_t at = 0U;

    while ((at < length) && (reader->status == CORELY_OK) && (reader->state != CORELY_HTTP_DONE))
    {
        if ((reader->state == CORELY_HTTP_BODY_SIZED) ||
            (reader->state == CORELY_HTTP_BODY_TO_CLOSE) ||
            (reader->state == CORELY_HTTP_CHUNK_DATA))
        {
            at += take_body(reader, &data[at], length - at);
        }
        else
        {
            reader->status = take_symbol(reader, (char)data[at]);
            at++;
        }
    }
    return reader->status;
}

bool corely_http_reader_done(const corely_http_reader_t *reader)
{
    return reader->state == CORELY_HTTP_DONE;
}

corely_status_t corely_http_reader_close(corely_http_reader_t *reader)
{
    if ((reader->status == CORELY_OK) && (reader->state == CORELY_HTTP_BODY_TO_CLOSE))
    {
        reader->state = CORELY_HTTP_DONE;
    }
    if ((reader->status == CORELY_OK) && (reader->state != CORELY_HTTP_DONE))
    {
        reader->status = CORELY_E_NO_LINK;
    }
    return reader->status;
}
