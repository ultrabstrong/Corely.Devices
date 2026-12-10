#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/host/https.h"
#include "corely/port/https.h"
#include "corely/status.h"

static corely_https_request_t current;
static bool ready;
static bool busy;

void corely_host_https_reset(void)
{
    memset(&current, 0, sizeof(current));
    ready = false;
    busy = false;
}

const corely_https_request_t *corely_host_https_request(void)
{
    return busy ? &current : NULL;
}

static char lower(char symbol)
{
    return ((symbol >= 'A') && (symbol <= 'Z')) ? (char)(symbol + ('a' - 'A')) : symbol;
}

static bool same_name(const char *left, const char *right)
{
    size_t at = 0U;

    while ((left[at] != '\0') && (lower(left[at]) == lower(right[at])))
    {
        at++;
    }
    return lower(left[at]) == lower(right[at]);
}

static void give_header(const corely_https_wanted_t *wanted,
                        const corely_host_https_answer_t *answer)
{
    wanted->out[0] = '\0';
    for (size_t i = 0U; i < answer->header_count; i++)
    {
        size_t length = strlen(answer->headers[i].value);
        if (same_name(wanted->name, answer->headers[i].name) && (length < wanted->capacity))
        {
            memcpy(wanted->out, answer->headers[i].value, length + 1U);
        }
    }
}

static corely_status_t give_body(const corely_host_https_answer_t *answer)
{
    if (answer->body_length == 0U)
    {
        return CORELY_OK;
    }
    if (current.sink != NULL)
    {
        return current.sink(current.context, answer->body, answer->body_length);
    }
    if (answer->body_length > current.capacity)
    {
        return CORELY_E_TOO_LARGE;
    }
    memcpy(current.out, answer->body, answer->body_length);
    return CORELY_OK;
}

corely_status_t corely_host_https_answer(const corely_host_https_answer_t *answer)
{
    corely_https_result_t result = {.status = answer->status};
    const corely_https_request_t request = current;

    if (!busy)
    {
        return CORELY_E_STATE;
    }
    if (answer->status == CORELY_OK)
    {
        for (size_t i = 0U; i < current.wanted_count; i++)
        {
            give_header(&current.wanted[i], answer);
        }
        result.code = answer->code;
        result.length = answer->body_length;
        result.status = give_body(answer);
    }
    busy = false;
    request.callback(request.context, &result);
    return CORELY_OK;
}

corely_status_t corely_https_init(const char *roots, size_t length)
{
    if ((roots == NULL) || (length == 0U))
    {
        return CORELY_E_INVALID;
    }
    ready = true;
    return CORELY_OK;
}

corely_status_t corely_https_start(const corely_https_request_t *request)
{
    if ((request == NULL) || (request->method == NULL) || (request->url == NULL) ||
        (request->callback == NULL) || (request->timeout_ms == 0U) ||
        ((request->out == NULL) && (request->sink == NULL)))
    {
        return CORELY_E_INVALID;
    }
    if ((!ready) || busy)
    {
        return CORELY_E_STATE;
    }
    current = *request;
    busy = true;
    return CORELY_OK;
}
