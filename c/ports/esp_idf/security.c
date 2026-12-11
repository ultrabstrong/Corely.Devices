#include "corely/esp/security.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/fmt.h"
#include "corely/status.h"
#include "esp_efuse.h"
#include "esp_efuse_chip.h"
#include "esp_efuse_table.h"
#include "esp_err.h"
#include "esp_flash_encrypt.h"

#define PRINT_CONTROL_BITS 2U
#define PRINT_NOTHING 3U

static unsigned is_set(const esp_efuse_desc_t *field[])
{
    return esp_efuse_read_field_bit(field) ? 1U : 0U;
}

static unsigned is_quiet(void)
{
    uint8_t control = 0U;

    return ((esp_efuse_read_field_blob(ESP_EFUSE_UART_PRINT_CONTROL, &control,
                                       PRINT_CONTROL_BITS) == ESP_OK) &&
            (control == PRINT_NOTHING))
               ? 1U
               : 0U;
}

static corely_status_t write_fuses(char *out, size_t capacity, size_t *written)
{
    bool is_release = esp_get_flash_encryption_mode() == ESP_FLASH_ENC_MODE_RELEASE;

    return corely_fmt(
        out, capacity, written,
        "boot=%u release=%u download=%u fixed=%u quiet=%u factory=%u revoked=%u%u%u version=%lu "
        "keys=",
        is_set(ESP_EFUSE_SECURE_BOOT_EN), is_release ? 1U : 0U,
        is_set(ESP_EFUSE_ENABLE_SECURITY_DOWNLOAD), is_set(ESP_EFUSE_WR_DIS_RD_DIS), is_quiet(),
        is_set(ESP_EFUSE_WR_DIS_BLOCK_USR_DATA), is_set(ESP_EFUSE_SECURE_BOOT_KEY_REVOKE0),
        is_set(ESP_EFUSE_SECURE_BOOT_KEY_REVOKE1), is_set(ESP_EFUSE_SECURE_BOOT_KEY_REVOKE2),
        (unsigned long)esp_efuse_read_secure_version());
}

corely_status_t corely_esp_security(char *out, size_t capacity)
{
    size_t at = 0U;

    if (out == NULL)
    {
        return CORELY_E_INVALID;
    }
    corely_status_t status = write_fuses(out, capacity, &at);
    for (int i = (int)EFUSE_BLK_KEY0; (i < (int)EFUSE_BLK_KEY_MAX) && (status == CORELY_OK); i++)
    {
        esp_efuse_block_t block = (esp_efuse_block_t)i;
        size_t written = 0U;

        status = corely_fmt(&out[at], capacity - at, &written, "%s%u%s",
                            (block == EFUSE_BLK_KEY0) ? "" : ",",
                            (unsigned)esp_efuse_get_key_purpose(block),
                            esp_efuse_get_key_dis_read(block) ? "h" : "");
        at += written;
    }
    return status;
}
