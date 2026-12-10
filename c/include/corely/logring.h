#ifndef CORELY_LOGRING_H
#define CORELY_LOGRING_H

#include <stddef.h>
#include <stdint.h>

#include "corely/ring.h"
#include "corely/status.h"

CORELY_MUST_CHECK corely_status_t corely_logring_append(corely_ring_t *ring, const char *line,
                                                        size_t length);

uint32_t corely_logring_start(const corely_ring_t *ring);

uint32_t corely_logring_end(const corely_ring_t *ring);

CORELY_MUST_CHECK corely_status_t corely_logring_read(const corely_ring_t *ring, uint32_t position,
                                                      char *out, size_t length);

#endif
