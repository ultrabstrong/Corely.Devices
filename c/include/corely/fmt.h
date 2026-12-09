#ifndef CORELY_FMT_H
#define CORELY_FMT_H

#include <stdarg.h>
#include <stddef.h>

#include "corely/status.h"

#if defined(__GNUC__) || defined(__clang__)
#define CORELY_PRINTF_LIKE(format_index, first_arg)                                                \
    __attribute__((format(printf, format_index, first_arg)))
#else
#define CORELY_PRINTF_LIKE(format_index, first_arg)
#endif

CORELY_MUST_CHECK corely_status_t corely_fmt(char *out, size_t capacity, size_t *written,
                                             const char *format, ...) CORELY_PRINTF_LIKE(4, 5);

CORELY_MUST_CHECK corely_status_t corely_fmt_cut_v(char *out, size_t capacity, size_t *written,
                                                   const char *format, va_list args)
    CORELY_PRINTF_LIKE(4, 0);

#endif
