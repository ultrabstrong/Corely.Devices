#include "corely/fmt.h"

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>

#include "corely/status.h"

corely_status_t corely_fmt(char *out, size_t capacity, size_t *written, const char *format, ...)
{
    if ((out == NULL) || (capacity == 0U) || (format == NULL))
    {
        return CORELY_E_INVALID;
    }

    va_list args;
    va_start(args, format);
    int needed = vsnprintf(out, capacity, format, args);
    va_end(args);

    if (needed < 0)
    {
        out[0] = '\0';
        return CORELY_E_INVALID;
    }
    if ((size_t)needed >= capacity)
    {
        out[0] = '\0';
        return CORELY_E_TOO_LARGE;
    }
    if (written != NULL)
    {
        *written = (size_t)needed;
    }
    return CORELY_OK;
}
