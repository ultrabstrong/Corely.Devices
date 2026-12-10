#include "corely/port/flash.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/ring.h"
#include "corely/status.h"
#include "hardware/flash.h"
#include "partition.h"

#define ERASED 0xFFU

_Static_assert(CORELY_RING_SECTOR_BYTES == FLASH_SECTOR_SIZE, "a ring sector is a flash sector");

static const pico_partition_t *partition_of(void *context)
{
    return (const pico_partition_t *)context;
}

static corely_status_t read(void *context, uint32_t offset, uint8_t *out, size_t length)
{
    const uint8_t *bytes = NULL;
    corely_status_t status = pico_partition_view(partition_of(context), offset, &bytes, length);

    if (status == CORELY_OK)
    {
        memcpy(out, bytes, length);
    }
    return status;
}

static corely_status_t blank(void *context, uint32_t offset, bool *is_blank, size_t length)
{
    const uint8_t *bytes = NULL;
    corely_status_t status = pico_partition_view(partition_of(context), offset, &bytes, length);

    if (status == CORELY_OK)
    {
        *is_blank = true;
        for (size_t i = 0U; *is_blank && (i < length); i++)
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
    return is_blank ? pico_partition_write(partition_of(context), offset, data, length)
                    : CORELY_E_STATE;
}

static corely_status_t erase(void *context, uint32_t offset)
{
    return pico_partition_erase(partition_of(context), offset);
}

corely_status_t corely_flash_open(const char *partition, corely_ring_flash_t *flash,
                                  uint32_t *sectors)
{
    if ((partition == NULL) || (flash == NULL) || (sectors == NULL))
    {
        return CORELY_E_INVALID;
    }
    pico_partition_t *found = pico_partition_find(partition);
    if (found == NULL)
    {
        return CORELY_E_NOT_FOUND;
    }
    flash->context = found;
    flash->read = read;
    flash->blank = blank;
    flash->write = write;
    flash->erase = erase;
    *sectors = found->sectors;
    return CORELY_OK;
}
