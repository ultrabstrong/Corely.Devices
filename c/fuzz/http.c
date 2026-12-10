#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/http.h"

#define TEXT 512U
#define BODY 256U
#define DATE 32U

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static size_t read_in_pieces(corely_http_reader_t *reader, const corely_https_request_t *request,
                             const uint8_t *data, size_t size, size_t piece)
{
    size_t at = 0U;
    corely_status_t status = CORELY_OK;

    corely_http_reader_start(reader, request);
    while ((at < size) && (status == CORELY_OK))
    {
        size_t take = ((size - at) < piece) ? (size - at) : piece;
        status = corely_http_reader_feed(reader, &data[at], take);
        at += take;
    }
    (void)corely_http_reader_close(reader);
    return reader->length;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static uint8_t body[BODY];
    static char date[DATE];
    static char text[TEXT];
    const corely_https_wanted_t wanted = {.name = "Date", .out = date, .capacity = sizeof(date)};
    const corely_https_request_t request = {.method = "GET",
                                            .wanted = &wanted,
                                            .wanted_count = 1U,
                                            .out = body,
                                            .capacity = sizeof(body)};
    corely_http_reader_t whole;
    corely_http_reader_t split;
    corely_http_url_t url;

    size_t length = read_in_pieces(&whole, &request, data, size, (size > 0U) ? size : 1U);
    (void)read_in_pieces(&split, &request, data, size, 1U);
    if ((length > sizeof(body)) || (memchr(date, '\0', sizeof(date)) == NULL) ||
        (whole.status != split.status) || (whole.code != split.code) ||
        ((whole.status == CORELY_OK) && (whole.length != split.length)))
    {
        __builtin_trap();
    }
    if (size < sizeof(text))
    {
        memcpy(text, data, size);
        text[size] = '\0';
        if ((corely_http_url(&url, text) == CORELY_OK) && (url.target[0] != '/'))
        {
            __builtin_trap();
        }
    }
    return 0;
}
