#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/host/sntp.h"
#include "corely/port/sntp.h"
#include "corely/status.h"

static corely_sntp_callback_t heard;
static void *heard_context;

void corely_host_sntp_reset(void)
{
    heard = NULL;
    heard_context = NULL;
}

bool corely_host_sntp_asked(void)
{
    return heard != NULL;
}

corely_status_t corely_host_sntp_answer(int64_t unix_seconds)
{
    corely_sntp_callback_t callback = heard;

    if (callback == NULL)
    {
        return CORELY_E_STATE;
    }
    heard = NULL;
    callback(heard_context, unix_seconds);
    return CORELY_OK;
}

corely_status_t corely_sntp_ask(corely_sntp_callback_t callback, void *context)
{
    if (callback == NULL)
    {
        return CORELY_E_INVALID;
    }
    heard = callback;
    heard_context = context;
    return CORELY_OK;
}
