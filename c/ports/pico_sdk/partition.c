#include "partition.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/status.h"
#include "hardware/flash.h"
#include "hardware/regs/addressmap.h"
#include "pico/error.h"
#include "pico/flash.h"

#define SAFE_TIMEOUT_MS 1000U
#define ERASED 0xFF

typedef struct
{
    uint32_t offset;
    const uint8_t *page;
} change_t;

static pico_partition_t partitions[] = {
    {"store", 0x2A0000U, 32U},
    {"log", 0x2C0000U, 16U},
    {"held", 0x2D0000U, 8U},
};

pico_partition_t *pico_partition_find(const char *name)
{
    for (size_t i = 0U; i < (sizeof(partitions) / sizeof(partitions[0])); i++)
    {
        if (strcmp(partitions[i].name, name) == 0)
        {
            return &partitions[i];
        }
    }
    return NULL;
}

static corely_status_t check(const pico_partition_t *partition, uint32_t offset, size_t length)
{
    size_t bytes = (size_t)partition->sectors * FLASH_SECTOR_SIZE;

    return ((offset <= bytes) && (length <= (bytes - offset))) ? CORELY_OK : CORELY_E_INVALID;
}

static void change(void *context)
{
    const change_t *wanted = (const change_t *)context;

    if (wanted->page == NULL)
    {
        flash_range_erase(wanted->offset, FLASH_SECTOR_SIZE);
    }
    else
    {
        flash_range_program(wanted->offset, wanted->page, FLASH_PAGE_SIZE);
    }
}

static corely_status_t make(const change_t *wanted)
{
    change_t mine = *wanted;

    return (flash_safe_execute(change, &mine, SAFE_TIMEOUT_MS) == PICO_OK) ? CORELY_OK
                                                                           : CORELY_E_IO;
}

corely_status_t pico_partition_view(const pico_partition_t *partition, uint32_t offset,
                                    const uint8_t **bytes, size_t length)
{
    corely_status_t status = check(partition, offset, length);

    if (status == CORELY_OK)
    {
        *bytes = (const uint8_t *)(XIP_NOCACHE_NOALLOC_NOTRANSLATE_BASE +
                                   (uintptr_t)partition->offset + offset);
    }
    return status;
}

corely_status_t pico_partition_write(const pico_partition_t *partition, uint32_t offset,
                                     const uint8_t *data, size_t length)
{
    uint8_t page[FLASH_PAGE_SIZE];
    size_t written = 0U;
    corely_status_t status = check(partition, offset, length);

    while ((status == CORELY_OK) && (written < length))
    {
        uint32_t at = partition->offset + offset + (uint32_t)written;
        size_t skip = at % FLASH_PAGE_SIZE;
        size_t left = length - written;
        size_t room = FLASH_PAGE_SIZE - skip;
        size_t part = (left < room) ? left : room;
        const change_t wanted = {at - (uint32_t)skip, page};

        memset(page, ERASED, sizeof(page));
        memcpy(&page[skip], &data[written], part);
        status = make(&wanted);
        written += part;
    }
    return status;
}

corely_status_t pico_partition_erase(const pico_partition_t *partition, uint32_t offset)
{
    const change_t wanted = {partition->offset + offset, NULL};

    if (((offset % FLASH_SECTOR_SIZE) != 0U) ||
        (check(partition, offset, FLASH_SECTOR_SIZE) != CORELY_OK))
    {
        return CORELY_E_INVALID;
    }
    return make(&wanted);
}
