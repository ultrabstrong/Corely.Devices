#ifndef FAKE_FLASH_H
#define FAKE_FLASH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/ring.h"
#include "corely/status.h"
#include "unity.h"

#define FLASH_SECTORS 8U
#define FLASH_BLOCK 16U
#define FLASH_BYTES (FLASH_SECTORS * CORELY_RING_SECTOR_BYTES)
#define FLASH_NEVER UINT32_MAX

static uint8_t flash_bytes[FLASH_BYTES];
static bool flash_programmed[FLASH_BYTES / FLASH_BLOCK];
static uint32_t flash_erases[FLASH_SECTORS];
static uint32_t flash_cut_in;
static bool flash_off;
static bool flash_fails_reads;

static void flash_reset(void)
{
    memset(flash_bytes, 0xFF, sizeof(flash_bytes));
    memset(flash_programmed, 0, sizeof(flash_programmed));
    memset(flash_erases, 0, sizeof(flash_erases));
    flash_cut_in = FLASH_NEVER;
    flash_off = false;
    flash_fails_reads = false;
}

static bool flash_spend(void)
{
    if (flash_off)
    {
        return false;
    }
    if (flash_cut_in == 0U)
    {
        flash_off = true;
        return false;
    }
    if (flash_cut_in != FLASH_NEVER)
    {
        flash_cut_in--;
    }
    return true;
}

static corely_status_t flash_read(void *context, uint32_t offset, uint8_t *out, size_t length)
{
    (void)context;
    TEST_ASSERT_LESS_OR_EQUAL_size_t(FLASH_BYTES, offset + length);
    if (flash_fails_reads)
    {
        return CORELY_E_IO;
    }
    memcpy(out, &flash_bytes[offset], length);
    return CORELY_OK;
}

static corely_status_t flash_blank(void *context, uint32_t offset, bool *blank, size_t length)
{
    (void)context;
    TEST_ASSERT_LESS_OR_EQUAL_size_t(FLASH_BYTES, offset + length);
    if (flash_fails_reads)
    {
        return CORELY_E_IO;
    }
    *blank = true;
    for (size_t i = offset / FLASH_BLOCK; i < ((offset + length) / FLASH_BLOCK); i++)
    {
        *blank = *blank && (!flash_programmed[i]);
    }
    return CORELY_OK;
}

static corely_status_t flash_write(void *context, uint32_t offset, const uint8_t *data,
                                   size_t length)
{
    (void)context;
    TEST_ASSERT_LESS_OR_EQUAL_size_t(FLASH_BYTES, offset + length);
    TEST_ASSERT_EQUAL_size_t(0U, offset % FLASH_BLOCK);
    TEST_ASSERT_EQUAL_size_t(0U, length % FLASH_BLOCK);
    for (size_t i = 0U; i < length; i++)
    {
        size_t block = (offset + i) / FLASH_BLOCK;
        if ((i % FLASH_BLOCK) == 0U)
        {
            if (!flash_off)
            {
                TEST_ASSERT_FALSE_MESSAGE(flash_programmed[block], "a block was written twice");
            }
        }
        if (!flash_spend())
        {
            return CORELY_E_IO;
        }
        flash_programmed[block] = true;
        flash_bytes[offset + i] = data[i];
    }
    return CORELY_OK;
}

static corely_status_t flash_erase(void *context, uint32_t offset)
{
    (void)context;
    TEST_ASSERT_EQUAL_size_t(0U, offset % CORELY_RING_SECTOR_BYTES);
    for (size_t i = 0U; i < CORELY_RING_SECTOR_BYTES; i += FLASH_BLOCK)
    {
        if (!flash_spend())
        {
            return CORELY_E_IO;
        }
        size_t at = (offset + CORELY_RING_SECTOR_BYTES) - FLASH_BLOCK - i;
        memset(&flash_bytes[at], 0xFF, FLASH_BLOCK);
        flash_programmed[at / FLASH_BLOCK] = false;
    }
    flash_erases[offset / CORELY_RING_SECTOR_BYTES]++;
    return CORELY_OK;
}

static corely_ring_config_t flash_config(uint32_t record_bytes)
{
    const corely_ring_config_t config = {
        .flash = {NULL, flash_read, flash_blank, flash_write, flash_erase},
        .sectors = FLASH_SECTORS,
        .record_bytes = record_bytes,
        .boot = 3U,
    };

    return config;
}

#endif
