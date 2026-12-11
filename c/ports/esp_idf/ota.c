#include "corely/port/ota.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"
#include "esp_err.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "notes.h"

#define ENCRYPTED_BLOCK_BYTES 16U

static const esp_partition_t *spare;
static esp_ota_handle_t handle;
static uint32_t image;
static uint32_t written;
static bool open;
static bool complete;

static bool find_spare(void)
{
    if (spare == NULL)
    {
        spare = esp_ota_get_next_update_partition(NULL);
    }
    return spare != NULL;
}

uint32_t corely_ota_slot_bytes(void)
{
    return find_spare() ? spare->size : 0U;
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
    if (open)
    {
        (void)esp_ota_abort(handle);
    }
    open = esp_ota_begin(spare, OTA_WITH_SEQUENTIAL_WRITES, &handle) == ESP_OK;
    image = image_bytes;
    written = 0U;
    complete = false;
    return open ? CORELY_OK : CORELY_E_IO;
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
    if (esp_ota_write(handle, data, length) != ESP_OK)
    {
        (void)esp_ota_abort(handle);
        open = false;
        return CORELY_E_IO;
    }
    written += (uint32_t)length;
    return CORELY_OK;
}

static uint32_t settled(void)
{
    return open ? (written - (written % ENCRYPTED_BLOCK_BYTES)) : written;
}

corely_status_t corely_ota_read(uint32_t offset, uint8_t *out, size_t length)
{
    if ((offset > settled()) || (length > (settled() - offset)))
    {
        return CORELY_E_INVALID;
    }
    return (esp_partition_read(spare, offset, out, length) == ESP_OK) ? CORELY_OK : CORELY_E_IO;
}

corely_status_t corely_ota_finish(void)
{
    if (!open || (written != image))
    {
        return CORELY_E_STATE;
    }
    open = false;
    complete = esp_ota_end(handle) == ESP_OK;
    return complete ? CORELY_OK : CORELY_E_REFUSED;
}

corely_status_t corely_ota_try(const char *reason)
{
    if (!complete)
    {
        return CORELY_E_STATE;
    }
    if (esp_ota_set_boot_partition(spare) != ESP_OK)
    {
        return CORELY_E_REFUSED;
    }
    esp_note_restart(reason);
    esp_restart();
}

bool corely_ota_on_trial(void)
{
    esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;

    return (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK) &&
           (state == ESP_OTA_IMG_PENDING_VERIFY);
}

corely_status_t corely_ota_confirm(void)
{
    if (!corely_ota_on_trial())
    {
        return CORELY_E_STATE;
    }
    return (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) ? CORELY_OK : CORELY_E_IO;
}

void corely_ota_roll_back(const char *reason)
{
    if (corely_ota_on_trial())
    {
        esp_note_restart(reason);
        (void)esp_ota_mark_app_invalid_rollback_and_reboot();
        esp_restart();
    }
}
