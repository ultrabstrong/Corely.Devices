#include "records.h"

#include <stddef.h>
#include <stdint.h>

#include "corely/esp/records.h"
#include "corely/status.h"
#include "esp_err.h"
#include "nvs.h"
#include "nvs_flash.h"

static corely_status_t explain(esp_err_t error)
{
    switch (error)
    {
        case ESP_OK:
            return CORELY_OK;
        case ESP_ERR_NVS_NOT_FOUND:
            return CORELY_E_NOT_FOUND;
        case ESP_ERR_NVS_INVALID_LENGTH:
            return CORELY_E_TOO_LARGE;
        case ESP_ERR_NVS_NOT_ENOUGH_SPACE:
            return CORELY_E_FULL;
        case ESP_ERR_NVS_NOT_INITIALIZED:
            return CORELY_E_STATE;
        case ESP_ERR_NVS_INVALID_NAME:
        case ESP_ERR_NVS_KEY_TOO_LONG:
            return CORELY_E_INVALID;
        default:
            return CORELY_E_IO;
    }
}

corely_esp_records_t corely_esp_records_start(void)
{
    esp_err_t error = nvs_flash_init();

    if (error == ESP_OK)
    {
        return CORELY_ESP_RECORDS_KEPT;
    }
    if (error == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        return CORELY_ESP_RECORDS_TOO_NEW;
    }
    if ((error == ESP_ERR_NVS_NO_FREE_PAGES) && (nvs_flash_erase() == ESP_OK) &&
        (nvs_flash_init() == ESP_OK))
    {
        return CORELY_ESP_RECORDS_LOST;
    }
    return CORELY_ESP_RECORDS_BROKEN;
}

static esp_err_t commit(nvs_handle_t handle, esp_err_t error)
{
    return (error == ESP_OK) ? nvs_commit(handle) : error;
}

corely_status_t esp_record_get(const char *space, const char *key, uint8_t *out, size_t capacity,
                               size_t *length)
{
    nvs_handle_t handle = 0U;
    size_t found = 0U;

    *length = 0U;
    esp_err_t error = nvs_open(space, NVS_READONLY, &handle);
    if (error != ESP_OK)
    {
        return explain(error);
    }
    error = nvs_get_blob(handle, key, NULL, &found);
    if ((error == ESP_OK) && (found > capacity))
    {
        error = ESP_ERR_NVS_INVALID_LENGTH;
    }
    if ((error == ESP_OK) && (found > 0U))
    {
        error = nvs_get_blob(handle, key, out, &found);
    }
    nvs_close(handle);
    if (error == ESP_OK)
    {
        *length = found;
    }
    return explain(error);
}

corely_status_t esp_record_set(const char *space, const char *key, const uint8_t *value,
                               size_t length)
{
    nvs_handle_t handle = 0U;
    esp_err_t error = nvs_open(space, NVS_READWRITE, &handle);

    if (error != ESP_OK)
    {
        return explain(error);
    }
    error = commit(handle, nvs_set_blob(handle, key, value, length));
    nvs_close(handle);
    return explain(error);
}

corely_status_t esp_record_erase(const char *space, const char *key)
{
    nvs_handle_t handle = 0U;
    esp_err_t error = nvs_open(space, NVS_READWRITE, &handle);

    if (error != ESP_OK)
    {
        return explain(error);
    }
    error = nvs_erase_key(handle, key);
    error = (error == ESP_ERR_NVS_NOT_FOUND) ? ESP_OK : commit(handle, error);
    nvs_close(handle);
    return explain(error);
}

corely_status_t esp_records_erase(const char *space)
{
    nvs_handle_t handle = 0U;
    esp_err_t error = nvs_open(space, NVS_READWRITE, &handle);

    if (error != ESP_OK)
    {
        return explain(error);
    }
    error = commit(handle, nvs_erase_all(handle));
    nvs_close(handle);
    return explain(error);
}
