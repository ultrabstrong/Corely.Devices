#ifndef CORELY_PICO_RADIO_H
#define CORELY_PICO_RADIO_H

#include <stdbool.h>

#include "corely/status.h"

CORELY_MUST_CHECK corely_status_t corely_pico_radio_start(void);

bool corely_pico_radio_ready(void);

#endif
