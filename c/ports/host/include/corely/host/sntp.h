#ifndef CORELY_HOST_SNTP_H
#define CORELY_HOST_SNTP_H

#include <stdbool.h>
#include <stdint.h>

#include "corely/status.h"

void corely_host_sntp_reset(void);

bool corely_host_sntp_asked(void);

CORELY_MUST_CHECK corely_status_t corely_host_sntp_answer(int64_t unix_seconds);

#endif
