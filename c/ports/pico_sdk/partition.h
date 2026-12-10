#ifndef CORELY_PICO_PARTITION_H
#define CORELY_PICO_PARTITION_H

#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

typedef struct
{
    const char *name;
    uint32_t offset;
    uint32_t sectors;
} pico_partition_t;

pico_partition_t *pico_partition_find(const char *name);

CORELY_MUST_CHECK corely_status_t pico_partition_view(const pico_partition_t *partition,
                                                      uint32_t offset, const uint8_t **bytes,
                                                      size_t length);

CORELY_MUST_CHECK corely_status_t pico_partition_write(const pico_partition_t *partition,
                                                       uint32_t offset, const uint8_t *data,
                                                       size_t length);

CORELY_MUST_CHECK corely_status_t pico_partition_erase(const pico_partition_t *partition,
                                                       uint32_t offset);

#endif
