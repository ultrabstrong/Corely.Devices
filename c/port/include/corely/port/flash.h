#ifndef CORELY_PORT_FLASH_H
#define CORELY_PORT_FLASH_H

#include <stdint.h>

#include "corely/ring.h"
#include "corely/status.h"

CORELY_MUST_CHECK corely_status_t corely_flash_open(const char *partition,
                                                    corely_ring_flash_t *flash, uint32_t *sectors);

#endif
