#include "corely/port/device.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"
#include "esp_efuse.h"
#include "esp_efuse_chip.h"
#include "esp_err.h"
#include "esp_mac.h"
#include "esp_system.h"

#define FACTORY_BYTES 25U
#define BITS_PER_BYTE 8U

corely_status_t corely_device_mac(uint8_t out[CORELY_DEVICE_MAC_BYTES])
{
    if (out == NULL)
    {
        return CORELY_E_INVALID;
    }
    return (esp_efuse_mac_get_default(out) == ESP_OK) ? CORELY_OK : CORELY_E_IO;
}

corely_status_t corely_device_factory(uint8_t *out, size_t length)
{
    bool written = false;

    if ((out == NULL) || (length == 0U) || (length > FACTORY_BYTES))
    {
        return CORELY_E_INVALID;
    }
    if (esp_efuse_read_block(EFUSE_BLK_USER_DATA, out, 0U, length * BITS_PER_BYTE) != ESP_OK)
    {
        return CORELY_E_IO;
    }
    for (size_t i = 0U; i < length; i++)
    {
        written = written || (out[i] != 0U);
    }
    return written ? CORELY_OK : CORELY_E_NOT_FOUND;
}

const char *corely_device_chip(void)
{
    return CONFIG_IDF_TARGET;
}

uint32_t corely_device_heap_low(void)
{
    return esp_get_minimum_free_heap_size();
}
