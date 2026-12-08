#ifndef CORELY_HOST_OS_H
#define CORELY_HOST_OS_H

#include <stdint.h>

#include "corely/status.h"

#define CORELY_HOST_TASKS 16U
#define CORELY_HOST_TIMERS 32U
#define CORELY_HOST_STEPS 100000U

void corely_host_os_reset(uint32_t now_ms);

CORELY_MUST_CHECK corely_status_t corely_host_os_run(void);

CORELY_MUST_CHECK corely_status_t corely_host_os_advance(uint32_t elapsed_ms);

#endif
