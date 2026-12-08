#ifndef CORELY_STATUS_H
#define CORELY_STATUS_H

#if defined(__GNUC__) || defined(__clang__)
#define CORELY_MUST_CHECK __attribute__((warn_unused_result))
#else
#define CORELY_MUST_CHECK
#endif

typedef enum
{
    CORELY_OK = 0,
    CORELY_E_INVALID,
    CORELY_E_TOO_LARGE,
    CORELY_E_FULL,
    CORELY_E_NOT_FOUND,
    CORELY_E_TIMEOUT,
    CORELY_E_NO_LINK,
    CORELY_E_IO,
    CORELY_E_AUTH,
    CORELY_E_STATE,
    CORELY_E_REFUSED,
    CORELY_STATUS_COUNT
} corely_status_t;

const char *corely_status_name(corely_status_t status);

#endif
