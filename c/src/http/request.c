#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/bytes.h"
#include "corely/fmt.h"
#include "corely/http.h"
#include "corely/port/https.h"
#include "corely/status.h"

#define DEFAULT_PORT 443U
#define PORT_MAX 65535U
#define NUMBER_MAX 24U
#define FIRST_VISIBLE '!'
#define LAST_VISIBLE '~'

static const char scheme[] = "https://";

static size_t length_of(const char *text)
{
    size_t length = 0U;

    while (text[length] != '\0')
    {
        length++;
    }
    return length;
}

static bool is_secure(const char *url)
{
    size_t at = 0U;

    while ((scheme[at] != '\0') && (url[at] == scheme[at]))
    {
        at++;
    }
    return scheme[at] == '\0';
}

static bool is_host(char symbol)
{
    return ((symbol >= 'a') && (symbol <= 'z')) || ((symbol >= 'A') && (symbol <= 'Z')) ||
           ((symbol >= '0') && (symbol <= '9')) || (symbol == '-') || (symbol == '.');
}

static bool is_visible(char symbol)
{
    return (symbol >= FIRST_VISIBLE) && (symbol <= LAST_VISIBLE);
}

static bool read_port(uint16_t *port, const char **at)
{
    uint32_t value = 0U;
    const char *digit = *at;

    while ((*digit >= '0') && (*digit <= '9') && (value <= PORT_MAX))
    {
        value = (value * 10U) + (uint32_t)(*digit - '0');
        digit++;
    }
    *at = digit;
    *port = (uint16_t)value;
    return (value > 0U) && (value <= PORT_MAX);
}

static bool is_target(const char *target)
{
    const char *at = target;

    while (is_visible(*at) && (*at != '#'))
    {
        at++;
    }
    return *at == '\0';
}

corely_status_t corely_http_url(corely_http_url_t *parsed, const char *url)
{
    size_t length = 0U;

    memset(parsed, 0, sizeof(*parsed));
    if (!is_secure(url))
    {
        return CORELY_E_INVALID;
    }
    const char *at = &url[sizeof(scheme) - 1U];
    while (is_host(at[length]))
    {
        length++;
    }
    if (length > CORELY_HTTP_HOST_MAX)
    {
        return CORELY_E_TOO_LARGE;
    }
    if (length == 0U)
    {
        return CORELY_E_INVALID;
    }
    memcpy(parsed->host, at, length);
    at = &at[length];
    parsed->port = DEFAULT_PORT;
    if (*at == ':')
    {
        at++;
        if (!read_port(&parsed->port, &at))
        {
            return CORELY_E_INVALID;
        }
    }
    parsed->target = (*at == '\0') ? "/" : at;
    return ((parsed->target[0] == '/') && is_target(parsed->target)) ? CORELY_OK : CORELY_E_INVALID;
}

static corely_status_t add(corely_bytes_t *head, const char *text)
{
    return corely_bytes_append(head, (const uint8_t *)text, length_of(text));
}

static corely_status_t add_all(corely_bytes_t *head, const char *const *texts, size_t count)
{
    corely_status_t status = CORELY_OK;

    for (size_t i = 0U; (i < count) && (status == CORELY_OK); i++)
    {
        status = add(head, texts[i]);
    }
    return status;
}

static bool is_word(const char *text)
{
    const char *at = text;

    while (is_visible(*at) && (*at != ':'))
    {
        at++;
    }
    return (at != text) && (*at == '\0');
}

static bool is_value(const char *text)
{
    const char *at = text;

    while (is_visible(*at) || (*at == ' '))
    {
        at++;
    }
    return *at == '\0';
}

static corely_status_t add_number(corely_bytes_t *head, const char *before, size_t number)
{
    char text[NUMBER_MAX];
    size_t written = 0U;
    corely_status_t status = corely_fmt(text, sizeof(text), &written, "%lu", (unsigned long)number);

    return (status == CORELY_OK) ? add_all(head, (const char *const[]){before, text}, 2U) : status;
}

static corely_status_t add_headers(corely_bytes_t *head, const corely_https_request_t *request)
{
    corely_status_t status = CORELY_OK;

    for (size_t i = 0U; (i < request->header_count) && (status == CORELY_OK); i++)
    {
        const corely_https_header_t *header = &request->headers[i];
        const char *const parts[] = {"\r\n", header->name, ": ", header->value};
        status = (is_word(header->name) && is_value(header->value)) ? add_all(head, parts, 4U)
                                                                    : CORELY_E_INVALID;
    }
    if ((status == CORELY_OK) && (request->body != NULL))
    {
        status = add_number(head, "\r\nContent-Length: ", request->body_length);
    }
    return (status == CORELY_OK) ? add(head, "\r\nConnection: close\r\n\r\n") : status;
}

corely_status_t corely_http_head(char *out, size_t capacity, size_t *length,
                                 const corely_https_request_t *request,
                                 const corely_http_url_t *url)
{
    corely_bytes_t head;
    const char *const start[] = {request->method, " ", url->target,
                                 " HTTP/1.1\r\nHost: ", url->host};
    corely_status_t status = CORELY_E_INVALID;

    *length = 0U;
    corely_bytes_init(&head, (uint8_t *)out, capacity);
    if (is_word(request->method))
    {
        status = add_all(&head, start, sizeof(start) / sizeof(start[0]));
    }
    if ((status == CORELY_OK) && (url->port != DEFAULT_PORT))
    {
        status = add_number(&head, ":", url->port);
    }
    if (status == CORELY_OK)
    {
        status = add_headers(&head, request);
    }
    *length = (status == CORELY_OK) ? head.length : 0U;
    return status;
}
