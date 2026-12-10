#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/host/ota.h"
#include "corely/port/ota.h"
#include "corely/port/power.h"
#include "corely/status.h"

static uint8_t slot[CORELY_HOST_OTA_SLOT_BYTES];
static uint32_t image;
static uint32_t written;
static uint32_t running;
static bool open;
static bool complete;
static bool trial;
static bool trying;
static bool failing;

void corely_host_ota_reset(void)
{
    written = 0U;
    running = 0U;
    open = false;
    complete = false;
    trial = false;
    trying = false;
    failing = false;
}

void corely_host_ota_fail(bool fails)
{
    failing = fails;
}

void corely_host_ota_restart(void)
{
    if (trial)
    {
        trial = false;
        running ^= 1U;
    }
    if (trying)
    {
        trying = false;
        trial = true;
        running ^= 1U;
    }
    open = false;
    complete = false;
}

uint32_t corely_host_ota_running(void)
{
    return running;
}

uint32_t corely_ota_slot_bytes(void)
{
    return CORELY_HOST_OTA_SLOT_BYTES;
}

corely_status_t corely_ota_begin(uint32_t image_bytes)
{
    if (image_bytes == 0U)
    {
        return CORELY_E_INVALID;
    }
    if (image_bytes > CORELY_HOST_OTA_SLOT_BYTES)
    {
        return CORELY_E_TOO_LARGE;
    }
    if (trial)
    {
        return CORELY_E_STATE;
    }
    if (failing)
    {
        return CORELY_E_IO;
    }
    image = image_bytes;
    written = 0U;
    open = true;
    complete = false;
    return CORELY_OK;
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
    if (failing)
    {
        return CORELY_E_IO;
    }
    memcpy(&slot[written], data, length);
    written += (uint32_t)length;
    return CORELY_OK;
}

corely_status_t corely_ota_read(uint32_t offset, uint8_t *out, size_t length)
{
    if ((offset > written) || (length > (written - offset)))
    {
        return CORELY_E_INVALID;
    }
    if (failing)
    {
        return CORELY_E_IO;
    }
    memcpy(out, &slot[offset], length);
    return CORELY_OK;
}

corely_status_t corely_ota_finish(void)
{
    if ((!open) || (written != image))
    {
        return CORELY_E_STATE;
    }
    if (failing)
    {
        return CORELY_E_IO;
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
    trying = true;
    corely_power_restart(reason);
    return CORELY_OK;
}

bool corely_ota_on_trial(void)
{
    return trial;
}

corely_status_t corely_ota_confirm(void)
{
    if (!trial)
    {
        return CORELY_E_STATE;
    }
    if (failing)
    {
        return CORELY_E_IO;
    }
    trial = false;
    return CORELY_OK;
}

void corely_ota_roll_back(const char *reason)
{
    if (trial)
    {
        corely_power_restart(reason);
    }
}
