#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/crc.h"
#include "corely/logring.h"
#include "corely/record.h"
#include "corely/ring.h"
#include "corely/status.h"

#define SECTORS 2U
#define FLASH_BYTES (SECTORS * CORELY_RING_SECTOR_BYTES)
#define RECORD 32U
#define FIELDS 24U
#define HEADER_CRC_AT 28U

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static uint8_t flash[FLASH_BYTES];

static corely_status_t flash_read(void *context, uint32_t offset, uint8_t *out, size_t length)
{
    (void)context;
    if ((offset > FLASH_BYTES) || (length > (FLASH_BYTES - offset)))
    {
        __builtin_trap();
    }
    memcpy(out, &flash[offset], length);
    return CORELY_OK;
}

static corely_status_t flash_blank(void *context, uint32_t offset, bool *blank, size_t length)
{
    uint8_t bytes[RECORD];

    if (length != sizeof(bytes))
    {
        __builtin_trap();
    }
    (void)flash_read(context, offset, bytes, sizeof(bytes));
    *blank = true;
    for (size_t i = 0U; i < sizeof(bytes); i++)
    {
        *blank = *blank && (bytes[i] == UINT8_MAX);
    }
    return CORELY_OK;
}

static corely_status_t flash_write(void *context, uint32_t offset, const uint8_t *in, size_t length)
{
    (void)context;
    if ((offset > FLASH_BYTES) || (length > (FLASH_BYTES - offset)))
    {
        __builtin_trap();
    }
    memcpy(&flash[offset], in, length);
    return CORELY_OK;
}

static corely_status_t flash_erase(void *context, uint32_t offset)
{
    (void)context;
    if ((offset % CORELY_RING_SECTOR_BYTES) != 0U)
    {
        __builtin_trap();
    }
    memset(&flash[offset], UINT8_MAX, CORELY_RING_SECTOR_BYTES);
    return CORELY_OK;
}

static void check_header(uint8_t *header)
{
    uint32_t crc;

    header[0] = 0xC7U;
    header[1] = 1U;
    header[2] = RECORD;
    crc = corely_crc32(header, HEADER_CRC_AT);
    for (size_t i = 0U; i < sizeof(crc); i++)
    {
        header[HEADER_CRC_AT + i] = (uint8_t)(crc >> (8U * i));
    }
}

static void use_ring(const uint8_t *data, size_t size)
{
    const corely_ring_config_t config = {
        .flash = {NULL, flash_read, flash_blank, flash_write, flash_erase},
        .sectors = SECTORS,
        .record_bytes = RECORD,
    };
    static const uint8_t payload[RECORD] = {0U};
    corely_ring_t ring;
    char text[200];

    memset(flash, UINT8_MAX, sizeof(flash));
    memcpy(flash, data, (size < sizeof(flash)) ? size : sizeof(flash));
    if ((size > 0U) && ((data[0] & 1U) != 0U))
    {
        check_header(flash);
    }
    if (corely_ring_open(&ring, &config) != CORELY_OK)
    {
        __builtin_trap();
    }
    (void)corely_logring_read(&ring, corely_logring_start(&ring), text, sizeof(text));
    uint32_t index = ring.next;
    uint8_t got[RECORD];
    if ((corely_ring_append(&ring, payload) != CORELY_OK) ||
        (corely_ring_read(&ring, index, got) != CORELY_OK))
    {
        if (index < (UINT32_MAX - (4U * ring.slots)))
        {
            __builtin_trap();
        }
    }
    (void)corely_ring_consume(&ring, ring.next);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    uint8_t fields[FIELDS];
    const corely_record_target_t target = {1U, fields, sizeof(fields)};

    if (size > 0U)
    {
        (void)corely_record_read(data, size, &target);
    }
    use_ring(data, size);
    return 0;
}
