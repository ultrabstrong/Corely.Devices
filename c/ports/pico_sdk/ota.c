#include "corely/port/ota.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "boot/picobin.h"
#include "corely/port/power.h"
#include "corely/status.h"
#include "hardware/flash.h"
#include "hardware/regs/addressmap.h"
#include "partition.h"
#include "pico/bootrom.h"
#include "pico/error.h"
#include "pico/flash.h"
#include "restart.h"

#define SAFE_TIMEOUT_MS 1000U
#define PARTITION_LSB 24U
#define INFO_WORDS 3U

typedef struct
{
    rom_connect_internal_flash_fn connect;
    rom_flash_exit_xip_fn exit_xip;
    rom_explicit_buy_fn buy;
    int result;
} purchase_t;

static uint8_t workspace[FLASH_SECTOR_SIZE] __attribute__((aligned(4)));
static pico_partition_t spare = {.name = "spare"};
static uint32_t image;
static uint32_t written;
static uint32_t erased;
static bool open;
static bool complete;
static bool bought;

static bool find_spare(void)
{
    uint32_t info[INFO_WORDS] = {0};
    boot_info_t boot;

    if (spare.sectors != 0U)
    {
        return true;
    }
    if (!rom_get_boot_info(&boot) || (boot.partition < 0) || (boot.partition > 1) ||
        (rom_load_partition_table(workspace, sizeof(workspace), false) != BOOTROM_OK))
    {
        return false;
    }
    uint32_t other = 1U - (uint32_t)boot.partition;
    if (rom_get_partition_table_info(info, INFO_WORDS,
                                     PT_INFO_PARTITION_LOCATION_AND_FLAGS |
                                         PT_INFO_SINGLE_PARTITION | (other << PARTITION_LSB)) !=
        (int)INFO_WORDS)
    {
        return false;
    }
    uint32_t first = (info[1] & PICOBIN_PARTITION_LOCATION_FIRST_SECTOR_BITS) >>
                     PICOBIN_PARTITION_LOCATION_FIRST_SECTOR_LSB;
    uint32_t last = (info[1] & PICOBIN_PARTITION_LOCATION_LAST_SECTOR_BITS) >>
                    PICOBIN_PARTITION_LOCATION_LAST_SECTOR_LSB;
    spare.offset = first * FLASH_SECTOR_SIZE;
    spare.sectors = (last - first) + 1U;
    return true;
}

uint32_t corely_ota_slot_bytes(void)
{
    return find_spare() ? (spare.sectors * FLASH_SECTOR_SIZE) : 0U;
}

corely_status_t corely_ota_begin(uint32_t image_bytes)
{
    if (image_bytes == 0U)
    {
        return CORELY_E_INVALID;
    }
    if (!find_spare() || corely_ota_on_trial())
    {
        return CORELY_E_STATE;
    }
    if (image_bytes > corely_ota_slot_bytes())
    {
        return CORELY_E_TOO_LARGE;
    }
    image = image_bytes;
    written = 0U;
    erased = 0U;
    open = true;
    complete = false;
    return CORELY_OK;
}

static corely_status_t erase_up_to(uint32_t end)
{
    corely_status_t status = CORELY_OK;

    while ((status == CORELY_OK) && (erased < end))
    {
        status = pico_partition_erase(&spare, erased);
        erased += FLASH_SECTOR_SIZE;
    }
    return status;
}

corely_status_t corely_ota_write(const uint8_t *data, size_t length)
{
    if (!open)
    {
        return CORELY_E_STATE;
    }
    if (length > (image - written))
    {
        return CORELY_E_TOO_LARGE;
    }
    corely_status_t status = erase_up_to(written + (uint32_t)length);
    if (status == CORELY_OK)
    {
        status = pico_partition_write(&spare, written, data, length);
    }
    if (status != CORELY_OK)
    {
        open = false;
        return status;
    }
    written += (uint32_t)length;
    return CORELY_OK;
}

corely_status_t corely_ota_read(uint32_t offset, uint8_t *out, size_t length)
{
    const uint8_t *bytes = NULL;

    if ((offset > written) || (length > (written - offset)))
    {
        return CORELY_E_INVALID;
    }
    corely_status_t status = pico_partition_view(&spare, offset, &bytes, length);
    if (status == CORELY_OK)
    {
        memcpy(out, bytes, length);
    }
    return status;
}

corely_status_t corely_ota_finish(void)
{
    if (!open || (written != image))
    {
        return CORELY_E_STATE;
    }
    open = false;
    complete = true;
    return CORELY_OK;
}

corely_status_t corely_ota_try(const char *reason)
{
    if (!complete)
    {
        return CORELY_E_STATE;
    }
    pico_restart_into(XIP_BASE + spare.offset, reason);
}

bool corely_ota_on_trial(void)
{
    boot_info_t boot;

    return !bought && rom_get_boot_info(&boot) &&
           ((boot.tbyb_and_update_info & BOOT_TBYB_AND_UPDATE_FLAG_BUY_PENDING) != 0U);
}

static void __no_inline_not_in_flash_func(buy)(void *context)
{
    purchase_t *purchase = (purchase_t *)context;

    purchase->connect();
    purchase->exit_xip();
    purchase->result = purchase->buy(workspace, sizeof(workspace));
    flash_start_xip();
}

corely_status_t corely_ota_confirm(void)
{
    purchase_t purchase = {
        .connect = (rom_connect_internal_flash_fn)rom_func_lookup(ROM_FUNC_CONNECT_INTERNAL_FLASH),
        .exit_xip = (rom_flash_exit_xip_fn)rom_func_lookup(ROM_FUNC_FLASH_EXIT_XIP),
        .buy = (rom_explicit_buy_fn)rom_func_lookup(ROM_FUNC_EXPLICIT_BUY),
        .result = PICO_ERROR_GENERIC,
    };

    if (!corely_ota_on_trial())
    {
        return CORELY_E_STATE;
    }
    if ((flash_safe_execute(buy, &purchase, SAFE_TIMEOUT_MS) != PICO_OK) ||
        (purchase.result != BOOTROM_OK))
    {
        return CORELY_E_IO;
    }
    bought = true;
    return CORELY_OK;
}

void corely_ota_roll_back(const char *reason)
{
    if (corely_ota_on_trial())
    {
        corely_power_restart(reason);
    }
}
