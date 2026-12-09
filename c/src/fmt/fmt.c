#include "corely/fmt.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#include "corely/status.h"

static corely_status_t format_into(char *out, size_t capacity, size_t *written, bool cut,
                                   const char *format, va_list args) CORELY_PRINTF_LIKE(5, 0);

static corely_status_t format_into(char *out, size_t capacity, size_t *written, bool cut,
                                   const char *format, va_list args)
{
    if ((out == NULL) || (capacity == 0U) || (format == NULL))
    {
        return CORELY_E_INVALID;
    }

    int needed = vsnprintf(out, capacity, format, args);

    if (needed < 0)
    {
        out[0] = '\0';
        return CORELY_E_INVALID;
    }
    if ((size_t)needed >= capacity)
    {
        if (!cut)
        {
            out[0] = '\0';
        }
        if (cut && (written != NULL))
        {
            *written = capacity - 1U;
        }
        return CORELY_E_TOO_LARGE;
    }
    if (written != NULL)
    {
        *written = (size_t)needed;
    }
    return CORELY_OK;
}

corely_status_t corely_fmt(char *out, size_t capacity, size_t *written, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    corely_status_t status = format_into(out, capacity, written, false, format, args);
    va_end(args);
    return status;
}

corely_status_t corely_fmt_cut_v(char *out, size_t capacity, size_t *written, const char *format,
                                 va_list args)
{
    return format_into(out, capacity, written, true, format, args);
}
