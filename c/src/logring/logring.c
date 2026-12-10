#include "corely/logring.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/ring.h"
#include "corely/status.h"

static size_t least(size_t a, size_t b)
{
    return (a < b) ? a : b;
}

corely_status_t corely_logring_append(corely_ring_t *ring, const char *line, size_t length)
{
    uint8_t payload[CORELY_RING_PAYLOAD_MAX];
    size_t room = corely_ring_payload(ring);
    size_t at = 0U;

    if ((line == NULL) && (length > 0U))
    {
        return CORELY_E_INVALID;
    }
    while (at <= length)
    {
        size_t take = least(length - at, room);
        memset(payload, '\n', sizeof(payload));
        if (take > 0U)
        {
            memcpy(payload, &line[at], take);
        }
        corely_status_t status = corely_ring_append(ring, payload);
        if (status != CORELY_OK)
        {
            return status;
        }
        at += room;
    }
    return CORELY_OK;
}

uint32_t corely_logring_start(const corely_ring_t *ring)
{
    return ring->start * corely_ring_payload(ring);
}

uint32_t corely_logring_end(const corely_ring_t *ring)
{
    return ring->next * corely_ring_payload(ring);
}

corely_status_t corely_logring_read(const corely_ring_t *ring, uint32_t position, char *out,
                                    size_t length)
{
    uint8_t payload[CORELY_RING_PAYLOAD_MAX];
    uint32_t room = corely_ring_payload(ring);
    size_t done = 0U;

    if ((out == NULL) && (length > 0U))
    {
        return CORELY_E_INVALID;
    }
    while (done < length)
    {
        uint32_t at = position + (uint32_t)done;
        size_t skipped = at % room;
        size_t take = least(length - done, room - skipped);
        corely_status_t status = corely_ring_read(ring, at / room, payload);
        if (status == CORELY_E_NOT_FOUND)
        {
            memset(payload, '\n', sizeof(payload));
        }
        else if (status != CORELY_OK)
        {
            return status;
        }
        else
        {
        }
        memcpy(&out[done], &payload[skipped], take);
        done += take;
    }
    return CORELY_OK;
}
