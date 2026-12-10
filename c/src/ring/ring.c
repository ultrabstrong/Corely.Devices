#include "corely/ring.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/crc.h"
#include "corely/status.h"

#define BLOCK_BYTES 16U
#define SECTORS_MIN 2U
#define INDEX_BYTES 4U
#define WORK_BYTES (INDEX_BYTES + CORELY_RING_RECORD_MAX)
#define BYTE_BITS 8U
#define KIND_DATA 0x01U
#define KIND_MARK 0x02U
#define MAGIC 0xC7U
#define LAYOUT 0x01U
#define SEQUENCE_AT 4U
#define BOOT_AT 8U
#define HEADER_CRC_AT 28U

static void put_u32(uint8_t *out, uint32_t value)
{
    for (size_t i = 0U; i < INDEX_BYTES; i++)
    {
        out[i] = (uint8_t)(value >> (BYTE_BITS * i));
    }
}

static uint32_t get_u32(const uint8_t *in)
{
    uint32_t value = 0U;

    for (size_t i = 0U; i < INDEX_BYTES; i++)
    {
        value |= (uint32_t)in[i] << (BYTE_BITS * i);
    }
    return value;
}

static uint32_t sector_offset(const corely_ring_t *ring, uint32_t sequence)
{
    return (sequence % ring->config.sectors) * CORELY_RING_SECTOR_BYTES;
}

static uint32_t record_offset(const corely_ring_t *ring, uint32_t index)
{
    return sector_offset(ring, index / ring->slots) + CORELY_RING_HEADER_BYTES +
           ((index % ring->slots) * ring->config.record_bytes);
}

static uint32_t oldest_kept(const corely_ring_t *ring, uint32_t head)
{
    return (head < ring->config.sectors) ? 0U
                                         : (((head - ring->config.sectors) + 1U) * ring->slots);
}

static void raise_start(corely_ring_t *ring, uint32_t start)
{
    if (start > ring->start)
    {
        ring->start = start;
    }
}

static void fill_header(const corely_ring_t *ring, uint32_t sequence,
                        uint8_t header[CORELY_RING_HEADER_BYTES])
{
    memset(header, 0, CORELY_RING_HEADER_BYTES);
    header[0] = MAGIC;
    header[1] = LAYOUT;
    header[2] = (uint8_t)ring->config.record_bytes;
    put_u32(&header[SEQUENCE_AT], sequence);
    put_u32(&header[BOOT_AT], ring->config.boot);
    put_u32(&header[HEADER_CRC_AT], corely_crc32(header, HEADER_CRC_AT));
}

static bool is_header(const corely_ring_t *ring, uint32_t sector,
                      const uint8_t header[CORELY_RING_HEADER_BYTES])
{
    return (header[0] == MAGIC) && (header[1] == LAYOUT) &&
           (header[2] == (uint8_t)ring->config.record_bytes) &&
           (get_u32(&header[HEADER_CRC_AT]) == corely_crc32(header, HEADER_CRC_AT)) &&
           ((get_u32(&header[SEQUENCE_AT]) % ring->config.sectors) == sector);
}

static corely_status_t find_head(const corely_ring_t *ring, bool *found, uint32_t *head)
{
    const corely_ring_flash_t *flash = &ring->config.flash;

    *found = false;
    *head = 0U;
    for (uint32_t sector = 0U; sector < ring->config.sectors; sector++)
    {
        uint8_t header[CORELY_RING_HEADER_BYTES];
        corely_status_t status =
            flash->read(flash->context, sector_offset(ring, sector), header, sizeof(header));
        if (status != CORELY_OK)
        {
            return status;
        }
        if (is_header(ring, sector, header))
        {
            uint32_t sequence = get_u32(&header[SEQUENCE_AT]);
            *head = (sequence > *head) ? sequence : *head;
            *found = true;
        }
    }
    return CORELY_OK;
}

static corely_status_t find_next(corely_ring_t *ring, uint32_t head)
{
    const corely_ring_flash_t *flash = &ring->config.flash;
    uint32_t first = head * ring->slots;
    bool blank = true;

    ring->sector_end = first + ring->slots;
    ring->next = ring->sector_end;
    while (ring->next > first)
    {
        corely_status_t status = flash->blank(flash->context, record_offset(ring, ring->next - 1U),
                                              &blank, ring->config.record_bytes);
        if (status != CORELY_OK)
        {
            return status;
        }
        if (!blank)
        {
            break;
        }
        ring->next--;
    }
    return CORELY_OK;
}

static uint16_t record_crc(const corely_ring_t *ring, const uint8_t work[WORK_BYTES])
{
    return corely_crc16(work, (INDEX_BYTES + ring->config.record_bytes) - sizeof(uint16_t));
}

static corely_status_t load(const corely_ring_t *ring, uint32_t index, uint8_t work[WORK_BYTES])
{
    const corely_ring_flash_t *flash = &ring->config.flash;
    uint32_t length = ring->config.record_bytes;

    put_u32(work, index);
    corely_status_t status =
        flash->read(flash->context, record_offset(ring, index), &work[INDEX_BYTES], length);
    if (status != CORELY_OK)
    {
        return status;
    }
    const uint8_t *stored = &work[(INDEX_BYTES + length) - sizeof(uint16_t)];
    uint16_t crc = (uint16_t)(stored[0] | ((uint32_t)stored[1] << BYTE_BITS));
    return (crc == record_crc(ring, work)) ? CORELY_OK : CORELY_E_NOT_FOUND;
}

static corely_status_t find_mark(corely_ring_t *ring)
{
    uint8_t work[WORK_BYTES];
    const uint8_t *record = &work[INDEX_BYTES];

    for (uint32_t index = ring->next; index > ring->start; index--)
    {
        corely_status_t status = load(ring, index - 1U, work);
        if ((status != CORELY_OK) && (status != CORELY_E_NOT_FOUND))
        {
            return status;
        }
        if ((status == CORELY_OK) && (record[0] == KIND_MARK))
        {
            uint32_t before = get_u32(&record[1]);
            if (before < index)
            {
                raise_start(ring, (before == (index - 1U)) ? index : before);
                return CORELY_OK;
            }
        }
    }
    return CORELY_OK;
}

static corely_status_t start_sector(corely_ring_t *ring)
{
    const corely_ring_flash_t *flash = &ring->config.flash;
    uint32_t sequence = ring->next / ring->slots;
    uint32_t offset = sector_offset(ring, sequence);

    raise_start(ring, oldest_kept(ring, sequence));
    corely_status_t status = flash->erase(flash->context, offset);
    if (status == CORELY_OK)
    {
        uint8_t header[CORELY_RING_HEADER_BYTES];
        fill_header(ring, sequence, header);
        status = flash->write(flash->context, offset, header, sizeof(header));
    }
    if (status == CORELY_OK)
    {
        ring->sector_end = ring->next + ring->slots;
    }
    return status;
}

static corely_status_t store(corely_ring_t *ring, uint8_t kind, const uint8_t *payload)
{
    const corely_ring_flash_t *flash = &ring->config.flash;
    uint8_t work[WORK_BYTES];
    uint32_t length = ring->config.record_bytes;

    if (ring->next == ring->sector_end)
    {
        corely_status_t status = start_sector(ring);
        if (status != CORELY_OK)
        {
            return status;
        }
    }
    put_u32(work, ring->next);
    work[INDEX_BYTES] = kind;
    memcpy(&work[INDEX_BYTES + 1U], payload, corely_ring_payload(ring));
    uint16_t crc = record_crc(ring, work);
    work[(INDEX_BYTES + length) - 2U] = (uint8_t)(crc & UINT8_MAX);
    work[(INDEX_BYTES + length) - 1U] = (uint8_t)(crc >> BYTE_BITS);
    uint32_t offset = record_offset(ring, ring->next);
    ring->next++;
    return flash->write(flash->context, offset, &work[INDEX_BYTES], length);
}

static bool is_usable(const corely_ring_config_t *config)
{
    return (config->flash.read != NULL) && (config->flash.blank != NULL) &&
           (config->flash.write != NULL) && (config->flash.erase != NULL) &&
           (config->sectors >= SECTORS_MIN) && (config->record_bytes >= BLOCK_BYTES) &&
           (config->record_bytes <= CORELY_RING_RECORD_MAX) &&
           ((config->record_bytes % BLOCK_BYTES) == 0U);
}

corely_status_t corely_ring_open(corely_ring_t *ring, const corely_ring_config_t *config)
{
    bool found = false;
    uint32_t head = 0U;

    if ((ring == NULL) || (config == NULL) || (!is_usable(config)))
    {
        return CORELY_E_INVALID;
    }
    memset(ring, 0, sizeof(*ring));
    ring->config = *config;
    ring->slots = (CORELY_RING_SECTOR_BYTES - CORELY_RING_HEADER_BYTES) / config->record_bytes;
    corely_status_t status = find_head(ring, &found, &head);
    if ((status != CORELY_OK) || (!found))
    {
        return status;
    }
    ring->start = oldest_kept(ring, head);
    status = find_next(ring, head);
    return (status == CORELY_OK) ? find_mark(ring) : status;
}

uint32_t corely_ring_payload(const corely_ring_t *ring)
{
    return ring->config.record_bytes - CORELY_RING_OVERHEAD;
}

corely_status_t corely_ring_append(corely_ring_t *ring, const uint8_t *payload)
{
    return (payload == NULL) ? CORELY_E_INVALID : store(ring, KIND_DATA, payload);
}

corely_status_t corely_ring_read(const corely_ring_t *ring, uint32_t index, uint8_t *payload)
{
    uint8_t work[WORK_BYTES];

    if (payload == NULL)
    {
        return CORELY_E_INVALID;
    }
    if ((index < ring->start) || (index >= ring->next))
    {
        return CORELY_E_NOT_FOUND;
    }
    corely_status_t status = load(ring, index, work);
    if (status != CORELY_OK)
    {
        return status;
    }
    if (work[INDEX_BYTES] != KIND_DATA)
    {
        return CORELY_E_NOT_FOUND;
    }
    memcpy(payload, &work[INDEX_BYTES + 1U], corely_ring_payload(ring));
    return CORELY_OK;
}

corely_status_t corely_ring_consume(corely_ring_t *ring, uint32_t before)
{
    uint8_t payload[CORELY_RING_PAYLOAD_MAX] = {0U};

    if (before > ring->next)
    {
        return CORELY_E_INVALID;
    }
    if (before <= ring->start)
    {
        return CORELY_OK;
    }
    put_u32(payload, before);
    corely_status_t status = store(ring, KIND_MARK, payload);
    if (status == CORELY_OK)
    {
        raise_start(ring, ((before + 1U) == ring->next) ? ring->next : before);
    }
    return status;
}

corely_status_t corely_ring_clear(corely_ring_t *ring)
{
    const corely_ring_flash_t *flash = &ring->config.flash;

    ring->next = ((ring->next + ring->slots) - 1U) / ring->slots * ring->slots;
    ring->start = ring->next;
    ring->sector_end = ring->next;
    for (uint32_t sector = 0U; sector < ring->config.sectors; sector++)
    {
        corely_status_t status = flash->erase(flash->context, sector_offset(ring, sector));
        if (status != CORELY_OK)
        {
            return status;
        }
    }
    return CORELY_OK;
}
