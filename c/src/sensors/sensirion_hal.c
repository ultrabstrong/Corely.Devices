#include <stddef.h>
#include <stdint.h>

#include "corely/port/i2c.h"
#include "corely/port/os.h"
#include "corely/status.h"
#include "sensirion_hal_internal.h"
#include "sensirion_i2c_hal.h"

#define TRANSFER_TIMEOUT_MS 20U
#define MICROSECONDS_PER_MILLISECOND 1000U
#define HAL_FAILED (-1)

static corely_status_t last_status = CORELY_OK;

corely_status_t corely_sensirion_last_status(void)
{
    return last_status;
}

void corely_sensirion_clear_status(void)
{
    last_status = CORELY_OK;
}

static int8_t finish(corely_status_t status)
{
    last_status = status;
    return (status == CORELY_OK) ? 0 : HAL_FAILED;
}

int8_t sensirion_i2c_hal_read(uint8_t address, uint8_t *data, uint8_t count)
{
    corely_i2c_transfer_t transfer = {address, NULL, 0U, data, count, TRANSFER_TIMEOUT_MS};

    return finish(corely_i2c_transfer(&transfer));
}

int8_t sensirion_i2c_hal_write(uint8_t address, const uint8_t *data, uint8_t count)
{
    corely_i2c_transfer_t transfer = {address, data, count, NULL, 0U, TRANSFER_TIMEOUT_MS};

    return finish(corely_i2c_transfer(&transfer));
}

void sensirion_i2c_hal_sleep_usec(uint32_t useconds)
{
    uint32_t whole = useconds / MICROSECONDS_PER_MILLISECOND;
    uint32_t part = ((useconds % MICROSECONDS_PER_MILLISECOND) > 0U) ? 1U : 0U;

    corely_os_delay_ms(whole + part);
}
