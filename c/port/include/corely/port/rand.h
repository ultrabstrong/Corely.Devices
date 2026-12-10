#ifndef CORELY_PORT_RAND_H
#define CORELY_PORT_RAND_H

#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

CORELY_MUST_CHECK corely_status_t corely_rand_fill(uint8_t *out, size_t length);

#endif
