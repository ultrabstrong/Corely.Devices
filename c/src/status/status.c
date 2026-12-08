#include "corely/status.h"

static const char *const names[CORELY_STATUS_COUNT] = {
    [CORELY_OK] = "ok",
    [CORELY_E_INVALID] = "invalid",
    [CORELY_E_TOO_LARGE] = "too_large",
    [CORELY_E_FULL] = "full",
    [CORELY_E_NOT_FOUND] = "not_found",
    [CORELY_E_TIMEOUT] = "timeout",
    [CORELY_E_NO_LINK] = "no_link",
    [CORELY_E_IO] = "io",
    [CORELY_E_AUTH] = "auth",
    [CORELY_E_STATE] = "state",
    [CORELY_E_REFUSED] = "refused",
};

const char *corely_status_name(corely_status_t status)
{
    if ((unsigned int)status >= (unsigned int)CORELY_STATUS_COUNT)
    {
        return "unknown";
    }
    return names[status];
}
