#ifndef CORELY_RING_H
#define CORELY_RING_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_RING_SECTOR_BYTES 4096U
#define CORELY_RING_HEADER_BYTES 32U
#define CORELY_RING_RECORD_MAX 64U
#define CORELY_RING_OVERHEAD 3U
#define CORELY_RING_PAYLOAD_MAX (CORELY_RING_RECORD_MAX - CORELY_RING_OVERHEAD)

typedef struct
{
    void *context;
    corely_status_t (*read)(void *context, uint32_t offset, uint8_t *out, size_t length);
    corely_status_t (*blank)(void *context, uint32_t offset, bool *blank, size_t length);
    corely_status_t (*write)(void *context, uint32_t offset, const uint8_t *data, size_t length);
    corely_status_t (*erase)(void *context, uint32_t offset);
} corely_ring_flash_t;

typedef struct
{
    corely_ring_flash_t flash;
    uint32_t sectors;
    uint32_t record_bytes;
    uint32_t boot;
} corely_ring_config_t;

typedef struct
{
    corely_ring_config_t config;
    uint32_t slots;
    uint32_t start;
    uint32_t next;
    uint32_t sector_end;
} corely_ring_t;

CORELY_MUST_CHECK corely_status_t corely_ring_open(corely_ring_t *ring,
                                                   const corely_ring_config_t *config);

uint32_t corely_ring_payload(const corely_ring_t *ring);

CORELY_MUST_CHECK corely_status_t corely_ring_append(corely_ring_t *ring, const uint8_t *payload);

CORELY_MUST_CHECK corely_status_t corely_ring_read(const corely_ring_t *ring, uint32_t index,
                                                   uint8_t *payload);

CORELY_MUST_CHECK corely_status_t corely_ring_consume(corely_ring_t *ring, uint32_t before);

CORELY_MUST_CHECK corely_status_t corely_ring_clear(corely_ring_t *ring);

#endif
