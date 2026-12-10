#ifndef CORELY_PORT_SNTP_H
#define CORELY_PORT_SNTP_H

#include <stdint.h>

#include "corely/status.h"

typedef void (*corely_sntp_callback_t)(void *context, int64_t unix_seconds);

CORELY_MUST_CHECK corely_status_t corely_sntp_ask(corely_sntp_callback_t callback, void *context);

#endif
