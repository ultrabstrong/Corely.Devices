#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/dl_identity.h"
#include "corely/dl_request.h"
#include "corely/dl_text.h"
#include "corely/fmt.h"
#include "corely/port/sha256.h"
#include "corely/status.h"

static const dl_text_t suffixes[DL_HEADER_COUNT] = {
    [DL_HEADER_TIME] = {"-Time", 5U},
    [DL_HEADER_SIGNATURE] = {"-Signature", 10U},
    [DL_HEADER_SETTINGS_ID] = {"-Settings-Id", 12U},
    [DL_HEADER_FIRMWARE] = {"-Firmware", 9U},
    [DL_HEADER_NEARBY_KEY] = {"-Nearby-Key", 11U},
};

static bool is_plain(dl_text_t text)
{
    if ((text.data == NULL) && (text.length > 0U))
    {
        return false;
    }
    for (size_t i = 0U; i < text.length; i++)
    {
        uint8_t byte = (uint8_t)text.data[i];
        if ((byte <= 0x20U) || (byte >= 0x7FU))
        {
            return false;
        }
    }
    return true;
}

static bool is_signable(const dl_request_t *request)
{
    return is_plain(request->method) && (request->method.length > 0U) && is_plain(request->path) &&
           (request->path.length > 0U) && is_plain(request->settings_id) &&
           is_plain(request->firmware) && (request->time >= 0) && (request->time <= UINT32_MAX) &&
           ((request->body != NULL) || (request->body_length == 0U));
}

static corely_status_t hash_line(corely_sha256_t *context, dl_text_t text)
{
    static const uint8_t newline = 0x0AU;
    corely_status_t status = CORELY_OK;

    if (text.length > 0U)
    {
        status = corely_sha256_update(context, (const uint8_t *)text.data, text.length);
    }
    if (status == CORELY_OK)
    {
        status = corely_sha256_update(context, &newline, 1U);
    }
    return status;
}

static corely_status_t hash_request(uint8_t digest[CORELY_SHA256_BYTES],
                                    const dl_request_t *request, dl_text_t time)
{
    const dl_text_t lines[] = {request->method, request->path, time, request->settings_id,
                               request->firmware};
    corely_sha256_t context;
    corely_status_t status = corely_sha256_start(&context);

    for (size_t i = 0U; (status == CORELY_OK) && (i < (sizeof(lines) / sizeof(lines[0]))); i++)
    {
        status = hash_line(&context, lines[i]);
    }
    if ((status == CORELY_OK) && (request->body_length > 0U))
    {
        status = corely_sha256_update(&context, request->body, request->body_length);
    }
    if (status == CORELY_OK)
    {
        status = corely_sha256_finish(&context, digest);
    }
    return status;
}

corely_status_t dl_request_sign(const dl_request_t *request, const dl_identity_t *identity,
                                dl_request_signed_t *out)
{
    uint8_t digest[CORELY_SHA256_BYTES];
    size_t written = 0U;

    if ((request == NULL) || (identity == NULL) || (out == NULL) || (!is_signable(request)))
    {
        return CORELY_E_INVALID;
    }
    corely_status_t status =
        corely_fmt(out->time, sizeof(out->time), &written, "%lu", (unsigned long)request->time);
    if (status == CORELY_OK)
    {
        dl_text_t time = {out->time, written};
        status = hash_request(digest, request, time);
    }
    if (status == CORELY_OK)
    {
        status = dl_identity_sign(identity, digest, out->signature);
    }
    return status;
}

corely_status_t dl_request_header_name(char *out, size_t capacity, dl_text_t prefix,
                                       dl_header_t header)
{
    if ((out == NULL) || (header >= DL_HEADER_COUNT) || (prefix.length == 0U) ||
        (!is_plain(prefix)))
    {
        return CORELY_E_INVALID;
    }
    dl_text_t suffix = suffixes[header];
    if ((prefix.length >= capacity) || (suffix.length >= (capacity - prefix.length)))
    {
        return CORELY_E_TOO_LARGE;
    }
    memcpy(out, prefix.data, prefix.length);
    memcpy(&out[prefix.length], suffix.data, suffix.length);
    out[prefix.length + suffix.length] = '\0';
    return CORELY_OK;
}

static bool same_text(const char *text, dl_text_t other)
{
    for (size_t i = 0U; i < other.length; i++)
    {
        if (dl_text_lower(text[i]) != dl_text_lower(other.data[i]))
        {
            return false;
        }
    }
    return true;
}

bool dl_request_is_header(dl_text_t name, dl_header_t header, dl_text_t prefix)
{
    if ((name.data == NULL) || (prefix.data == NULL) || (header >= DL_HEADER_COUNT))
    {
        return false;
    }
    dl_text_t suffix = suffixes[header];
    return (name.length >= suffix.length) && ((name.length - suffix.length) == prefix.length) &&
           same_text(name.data, prefix) && same_text(&name.data[prefix.length], suffix);
}

static dl_text_t after_scheme(dl_text_t url)
{
    static const char mark[] = {':', '/', '/'};

    for (size_t i = 0U; (i + sizeof(mark)) <= url.length; i++)
    {
        if (memcmp(&url.data[i], mark, sizeof(mark)) == 0)
        {
            size_t skipped = i + sizeof(mark);
            dl_text_t rest = {&url.data[skipped], url.length - skipped};
            return rest;
        }
    }
    return url;
}

corely_status_t dl_request_authority(char *out, size_t capacity, dl_text_t url, size_t *written)
{
    if ((out == NULL) || (written == NULL) || (url.data == NULL))
    {
        return CORELY_E_INVALID;
    }
    dl_text_t rest = after_scheme(url);
    size_t length = 0U;
    while ((length < rest.length) && (rest.data[length] != '/') && (rest.data[length] != '?') &&
           (rest.data[length] != '#'))
    {
        if ((length + 1U) >= capacity)
        {
            return CORELY_E_TOO_LARGE;
        }
        out[length] = dl_text_lower(rest.data[length]);
        length++;
    }
    if (capacity == 0U)
    {
        return CORELY_E_TOO_LARGE;
    }
    out[length] = '\0';
    *written = length;
    return CORELY_OK;
}

dl_text_t dl_request_path(dl_text_t url)
{
    static const dl_text_t root = {"/", 1U};

    if (url.data == NULL)
    {
        return root;
    }
    dl_text_t rest = after_scheme(url);
    const char *slash = (rest.length == 0U) ? NULL : memchr(rest.data, '/', rest.length);
    if (slash == NULL)
    {
        return root;
    }
    dl_text_t path = {slash, rest.length - (size_t)(slash - rest.data)};
    return path;
}

typedef struct
{
    uint32_t year;
    uint32_t month;
    uint32_t day;
} date_t;

typedef struct
{
    size_t at;
    size_t digits;
    uint32_t most;
} field_t;

static bool read_number(const char *text, field_t field, uint32_t *value)
{
    uint32_t total = 0U;

    for (size_t i = 0U; i < field.digits; i++)
    {
        char symbol = text[field.at + i];
        if ((symbol < '0') || (symbol > '9'))
        {
            return false;
        }
        total = (total * 10U) + (uint32_t)(symbol - '0');
    }
    *value = total;
    return total <= field.most;
}

static bool read_month(const char *text, uint32_t *month)
{
    static const char names[] = "JanFebMarAprMayJunJulAugSepOctNovDec";

    for (uint32_t i = 0U; i < 12U; i++)
    {
        if (memcmp(text, &names[(size_t)i * 3U], 3U) == 0)
        {
            *month = i + 1U;
            return true;
        }
    }
    return false;
}

static int64_t days_from_civil(const date_t *date)
{
    uint32_t y = (date->month <= 2U) ? (date->year - 1U) : date->year;
    uint32_t era = y / 400U;
    uint32_t year_of_era = y - (era * 400U);
    uint32_t shifted = (date->month > 2U) ? (date->month - 3U) : (date->month + 9U);
    uint32_t day_of_year = (((153U * shifted) + 2U) / 5U) + date->day - 1U;
    uint32_t day_of_era =
        (year_of_era * 365U) + (year_of_era / 4U) - (year_of_era / 100U) + day_of_year;

    return ((int64_t)era * 146097) + (int64_t)day_of_era - 719468;
}

static bool is_a_date(const date_t *date)
{
    static const uint8_t days[] = {31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U};
    bool leap =
        ((date->year % 4U) == 0U) && (((date->year % 100U) != 0U) || ((date->year % 400U) == 0U));
    uint32_t last = days[date->month - 1U] + (((date->month == 2U) && leap) ? 1U : 0U);

    return (date->year >= 1970U) && (date->day >= 1U) && (date->day <= last);
}

corely_status_t dl_request_date(dl_text_t value, int64_t *seconds)
{
    static const char shape[] = "---, -- --- ---- --:--:-- GMT";
    date_t date = {0U, 0U, 0U};
    uint32_t hour = 0U;
    uint32_t minute = 0U;
    uint32_t second = 0U;

    if ((value.data == NULL) || (seconds == NULL) || (value.length != (sizeof(shape) - 1U)))
    {
        return CORELY_E_INVALID;
    }
    for (size_t i = 0U; i < value.length; i++)
    {
        if ((shape[i] != '-') && (shape[i] != value.data[i]))
        {
            return CORELY_E_INVALID;
        }
    }
    if ((!read_number(value.data, (field_t){5U, 2U, 31U}, &date.day)) ||
        (!read_month(&value.data[8], &date.month)) ||
        (!read_number(value.data, (field_t){12U, 4U, 9999U}, &date.year)) ||
        (!read_number(value.data, (field_t){17U, 2U, 23U}, &hour)) ||
        (!read_number(value.data, (field_t){20U, 2U, 59U}, &minute)) ||
        (!read_number(value.data, (field_t){23U, 2U, 60U}, &second)) || (!is_a_date(&date)))
    {
        return CORELY_E_INVALID;
    }
    *seconds = (days_from_civil(&date) * 86400) + ((int64_t)hour * 3600) + ((int64_t)minute * 60) +
               (int64_t)second;
    return CORELY_OK;
}
