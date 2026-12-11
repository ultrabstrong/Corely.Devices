#include <stddef.h>
#include <stdint.h>

#include "corely/port/device.h"
#include "corely/status.h"
#include "sdkconfig.h"

#if CONFIG_CORELY_SEALED_IDENTITY

#include <stdbool.h>
#include <string.h>

#include "bootloader_random.h"
#include "esp_efuse.h"
#include "esp_efuse_chip.h"
#include "esp_efuse_table.h"
#include "esp_err.h"
#include "esp_hmac.h"
#include "esp_random.h"

#define KEY_BYTES 32U

static const char label[] = "corely device identity";

static bool is_made(void)
{
    return esp_efuse_get_key_purpose(EFUSE_BLK_KEY4) == ESP_EFUSE_KEY_PURPOSE_HMAC_UP;
}

static bool is_storage_sealed(void)
{
    const esp_efuse_block_t storage =
        (esp_efuse_block_t)((int)EFUSE_BLK_KEY0 + CONFIG_NVS_SEC_HMAC_EFUSE_KEY_ID);

    return !esp_efuse_key_block_unused(storage);
}

static bool make(void)
{
    uint8_t key[KEY_BYTES];

    bootloader_random_enable();
    esp_fill_random(key, sizeof(key));
    bootloader_random_disable();
    bool made = esp_efuse_write_key(EFUSE_BLK_KEY4, ESP_EFUSE_KEY_PURPOSE_HMAC_UP, key,
                                    sizeof(key)) == ESP_OK;
    memset(key, 0, sizeof(key));
    return made;
}

static bool close_read_protection(void)
{
    return esp_efuse_read_field_bit(ESP_EFUSE_WR_DIS_RD_DIS) ||
           (esp_efuse_write_field_bit(ESP_EFUSE_WR_DIS_RD_DIS) == ESP_OK);
}

corely_status_t corely_device_seed(uint8_t out[CORELY_DEVICE_SEED_BYTES])
{
    if (out == NULL)
    {
        return CORELY_E_INVALID;
    }
    if (!is_storage_sealed())
    {
        return CORELY_E_STATE;
    }
    if ((!is_made() && !make()) || !close_read_protection())
    {
        return CORELY_E_IO;
    }
    return (esp_hmac_calculate(HMAC_KEY4, label, sizeof(label) - 1U, out) == ESP_OK) ? CORELY_OK
                                                                                     : CORELY_E_IO;
}

#else

#include "corely/port/rand.h"
#include "records.h"

#define SEED_KEY "seed"

corely_status_t corely_device_seed(uint8_t out[CORELY_DEVICE_SEED_BYTES])
{
    size_t length = 0U;

    if (out == NULL)
    {
        return CORELY_E_INVALID;
    }
    corely_status_t status =
        esp_record_get(ESP_RECORDS_DEVICE, SEED_KEY, out, CORELY_DEVICE_SEED_BYTES, &length);
    if ((status == CORELY_OK) && (length != CORELY_DEVICE_SEED_BYTES))
    {
        return CORELY_E_IO;
    }
    if (status != CORELY_E_NOT_FOUND)
    {
        return status;
    }
    status = corely_rand_fill(out, CORELY_DEVICE_SEED_BYTES);
    return (status == CORELY_OK)
               ? esp_record_set(ESP_RECORDS_DEVICE, SEED_KEY, out, CORELY_DEVICE_SEED_BYTES)
               : status;
}

#endif
