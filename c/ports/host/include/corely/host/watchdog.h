#ifndef CORELY_HOST_WATCHDOG_H
#define CORELY_HOST_WATCHDOG_H

#include <stdbool.h>

void corely_host_watchdog_reset(void);

bool corely_host_watchdog_started(void);

bool corely_host_watchdog_expired(void);

#endif
