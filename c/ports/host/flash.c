#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/host/flash.h"
#include "corely/port/flash.h"
#include "corely/ring.h"
#include "corely/status.h"

#define NAME_MAX 16U
#define ERASED 0xFFU
#define BYTES (CORELY_HOST_FLASH_SECTORS * CORELY_RING_SECTOR_BYTES)

typedef struct
{
    char name[NAME_MAX];
    uint8_t bytes[BYTES];
} partition_t;

static partition_t partitions[CORELY_HOST_FLASH_PARTITIONS];
static bool failing;
static uint32_t erases;

void corely_host_flash_reset(void)
{
    for (size_t i = 0U; i < CORELY_HOST_FLASH_PARTITIONS; i++)
    {
        memset(partitions[i].name, 0, sizeof(partitions[i].name));
        memset(partitions[i].bytes, ERASED, sizeof(partitions[i].bytes));
    }
    failing = false;
    erases = 0U;
}

void corely_host_flash_fail(bool fails)
{
    failing = fails;
}

uint32_t corely_host_flash_erases(void)
{
    return erases;
}

static corely_status_t check(uint32_t offset, size_t length)
{
    if ((offset > BYTES) || (length > (BYTES - offset)))
    {
        return CORELY_E_INVALID;
    }
    return failing ? CORELY_E_IO : CORELY_OK;
}

static corely_status_t read(void *context, uint32_t offset, uint8_t *out, size_t length)
{
    const partition_t *partition = (const partition_t *)context;
    corely_status_t status = check(offset, length);

    if (status == CORELY_OK)
    {
        memcpy(out, &partition->bytes[offset], length);
    }
    return status;
}

static corely_status_t blank(void *context, uint32_t offset, bool *is_blank, size_t length)
{
    const partition_t *partition = (const partition_t *)context;
    corely_status_t status = check(offset, length);

    if (status == CORELY_OK)
    {
        *is_blank = true;
        for (size_t i = 0U; i < length; i++)
        {
            *is_blank = *is_blank && (partition->bytes[offset + i] == ERASED);
        }
    }
    return status;
}

static corely_status_t write(void *context, uint32_t offset, const uint8_t *data, size_t length)
{
    partition_t *partition = (partition_t *)context;
    bool is_blank = false;
    corely_status_t status = blank(context, offset, &is_blank, length);

    if ((status == CORELY_OK) && !is_blank)
    {
        status = CORELY_E_STATE;
    }
    if (status == CORELY_OK)
    {
        memcpy(&partition->bytes[offset], data, length);
    }
    return status;
}

static corely_status_t erase(void *context, uint32_t offset)
{
    partition_t *partition = (partition_t *)context;
    corely_status_t status = check(offset, CORELY_RING_SECTOR_BYTES);

    if ((status == CORELY_OK) && ((offset % CORELY_RING_SECTOR_BYTES) != 0U))
    {
        status = CORELY_E_INVALID;
    }
    if (status == CORELY_OK)
    {
        memset(&partition->bytes[offset], ERASED, CORELY_RING_SECTOR_BYTES);
        erases++;
    }
    return status;
}

static partition_t *find(const char *name)
{
    for (size_t i = 0U; i < CORELY_HOST_FLASH_PARTITIONS; i++)
    {
        if (strcmp(partitions[i].name, name) == 0)
        {
            return &partitions[i];
        }
    }
    return NULL;
}

corely_status_t corely_flash_open(const char *partition, corely_ring_flash_t *flash,
                                  uint32_t *sectors)
{
    size_t length = (partition == NULL) ? 0U : strlen(partition);

    if ((length == 0U) || (length >= NAME_MAX) || (flash == NULL) || (sectors == NULL))
    {
        return CORELY_E_INVALID;
    }
    partition_t *found = find(partition);
    if (found == NULL)
    {
        found = find("");
    }
    if (found == NULL)
    {
        return CORELY_E_NOT_FOUND;
    }
    memcpy(found->name, partition, length + 1U);
    flash->context = found;
    flash->read = read;
    flash->blank = blank;
    flash->write = write;
    flash->erase = erase;
    *sectors = CORELY_HOST_FLASH_SECTORS;
    return CORELY_OK;
}
