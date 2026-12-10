#ifndef CORELY_PORT_WATCHDOG_H
#define CORELY_PORT_WATCHDOG_H

#include <stdint.h>

#include "corely/status.h"

CORELY_MUST_CHECK corely_status_t corely_watchdog_start(uint32_t timeout_ms);

void corely_watchdog_feed(void);

#endif
