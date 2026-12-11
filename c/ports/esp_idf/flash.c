#include "corely/port/flash.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/ring.h"
#include "corely/status.h"
#include "esp_err.h"
#include "esp_partition.h"

#define ERASED 0xFFU
#define CHUNK_BYTES 64U

static const esp_partition_t *partition_of(const void *context)
{
    return (const esp_partition_t *)context;
}

static corely_status_t explain(esp_err_t error)
{
    switch (error)
    {
        case ESP_OK:
            return CORELY_OK;
        case ESP_ERR_INVALID_ARG:
        case ESP_ERR_INVALID_SIZE:
            return CORELY_E_INVALID;
        default:
            return CORELY_E_IO;
    }
}

static corely_status_t read(void *context, uint32_t offset, uint8_t *out, size_t length)
{
    return explain(esp_partition_read(partition_of(context), offset, out, length));
}

static corely_status_t blank(void *context, uint32_t offset, bool *is_blank, size_t length)
{
    uint8_t bytes[CHUNK_BYTES];
    corely_status_t status = CORELY_OK;

    *is_blank = true;
    for (size_t at = 0U; *is_blank && (status == CORELY_OK) && (at < length); at += CHUNK_BYTES)
    {
        size_t left = length - at;
        size_t part = (left < CHUNK_BYTES) ? left : CHUNK_BYTES;

        status = explain(esp_partition_read_raw(partition_of(context), offset + at, bytes, part));
        for (size_t i = 0U; *is_blank && (status == CORELY_OK) && (i < part); i++)
        {
            *is_blank = bytes[i] == ERASED;
        }
    }
    return status;
}

static corely_status_t write(void *context, uint32_t offset, const uint8_t *data, size_t length)
{
    bool is_blank = false;
    corely_status_t status = blank(context, offset, &is_blank, length);

    if (status != CORELY_OK)
    {
        return status;
    }
    return is_blank ? explain(esp_partition_write(partition_of(context), offset, data, length))
                    : CORELY_E_STATE;
}

static corely_status_t erase(void *context, uint32_t offset)
{
    return explain(
        esp_partition_erase_range(partition_of(context), offset, CORELY_RING_SECTOR_BYTES));
}

corely_status_t corely_flash_open(const char *partition, corely_ring_flash_t *flash,
                                  uint32_t *sectors)
{
    if ((partition == NULL) || (flash == NULL) || (sectors == NULL))
    {
        return CORELY_E_INVALID;
    }
    const esp_partition_t *found =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, partition);
    if (found == NULL)
    {
        return CORELY_E_NOT_FOUND;
    }
    if (found->erase_size != CORELY_RING_SECTOR_BYTES)
    {
        return CORELY_E_INVALID;
    }
    flash->context = (void *)(uintptr_t)found;
    flash->read = read;
    flash->blank = blank;
    flash->write = write;
    flash->erase = erase;
    *sectors = found->size / CORELY_RING_SECTOR_BYTES;
    return CORELY_OK;
}
