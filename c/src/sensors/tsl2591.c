#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/port/i2c.h"
#include "corely/port/os.h"
#include "corely/status.h"
#include "corely/tsl2591.h"

#define TRANSFER_TIMEOUT_MS 20U
#define COMMAND 0xA0U
#define ENABLE 0x00U
#define CONTROL 0x01U
#define IDENTITY 0x12U
#define STATUS 0x13U
#define CHANNEL_DATA 0x14U
#define DEVICE_ID 0x50U
#define POWER_OFF 0x00U
#define POWER_AND_ALS 0x03U
#define GAIN_MEDIUM_100_MS 0x10U
#define VALID 0x01U
#define INTEGRATION_MAX_MS 105U
#define POLL_MS 5U
#define POLLS 4U
#define FULL_SCALE_100_MS 36863U
#define LUX_SCALE 408
#define LUX_DIVISOR 250
#define SEGMENT_ONE_FULL 100
#define SEGMENT_ONE_INFRARED 164
#define SEGMENT_TWO_FULL 59
#define SEGMENT_TWO_INFRARED 86

static corely_status_t write_register(uint8_t reg, uint8_t value)
{
    uint8_t bytes[2] = {(uint8_t)(COMMAND | reg), value};
    corely_i2c_transfer_t transfer = {CORELY_TSL2591_ADDRESS, bytes, sizeof(bytes), NULL, 0U,
                                      TRANSFER_TIMEOUT_MS};

    return corely_i2c_transfer(&transfer);
}

static corely_status_t read_registers(uint8_t reg, uint8_t *values, size_t length)
{
    uint8_t command = (uint8_t)(COMMAND | reg);
    corely_i2c_transfer_t transfer = {CORELY_TSL2591_ADDRESS, &command, 1U, values, length,
                                      TRANSFER_TIMEOUT_MS};

    return corely_i2c_transfer(&transfer);
}

corely_status_t corely_tsl2591_open(void)
{
    uint8_t identity = 0U;
    corely_status_t status = read_registers(IDENTITY, &identity, 1U);

    if (status != CORELY_OK)
    {
        return status;
    }
    if (identity != DEVICE_ID)
    {
        return CORELY_E_NOT_FOUND;
    }
    status = write_register(CONTROL, GAIN_MEDIUM_100_MS);
    if (status == CORELY_OK)
    {
        status = write_register(ENABLE, POWER_OFF);
    }
    return status;
}

static corely_status_t wait_valid(void)
{
    uint8_t state = 0U;

    corely_os_delay_ms(INTEGRATION_MAX_MS);
    for (uint32_t poll = 0U; poll <= POLLS; poll++)
    {
        corely_status_t status = read_registers(STATUS, &state, 1U);
        if ((status != CORELY_OK) || ((state & VALID) != 0U))
        {
            return status;
        }
        if (poll < POLLS)
        {
            corely_os_delay_ms(POLL_MS);
        }
    }
    return CORELY_E_TIMEOUT;
}

static uint32_t segment_millilux(int64_t weighted)
{
    if (weighted <= 0)
    {
        return 0U;
    }
    return (uint32_t)(((weighted * LUX_SCALE) + (LUX_DIVISOR / 2)) / LUX_DIVISOR);
}

static corely_status_t to_millilux(corely_tsl2591_reading_t *reading)
{
    int64_t full = reading->full;
    int64_t infrared = reading->infrared;

    if ((reading->full >= FULL_SCALE_100_MS) || (reading->infrared >= FULL_SCALE_100_MS))
    {
        return CORELY_E_TOO_LARGE;
    }
    if (reading->infrared > reading->full)
    {
        return CORELY_E_IO;
    }
    uint32_t one = segment_millilux((SEGMENT_ONE_FULL * full) - (SEGMENT_ONE_INFRARED * infrared));
    uint32_t two = segment_millilux((SEGMENT_TWO_FULL * full) - (SEGMENT_TWO_INFRARED * infrared));
    reading->millilux = (one > two) ? one : two;
    return CORELY_OK;
}

corely_status_t corely_tsl2591_read(corely_tsl2591_reading_t *reading)
{
    uint8_t data[4] = {0U, 0U, 0U, 0U};

    if (reading == NULL)
    {
        return CORELY_E_INVALID;
    }
    reading->millilux = 0U;
    corely_status_t status = write_register(ENABLE, POWER_AND_ALS);
    if (status == CORELY_OK)
    {
        status = wait_valid();
    }
    if (status == CORELY_OK)
    {
        status = read_registers(CHANNEL_DATA, data, sizeof(data));
    }
    corely_status_t stopped = write_register(ENABLE, POWER_OFF);
    if (status == CORELY_OK)
    {
        status = stopped;
    }
    if (status != CORELY_OK)
    {
        return status;
    }
    reading->full = (uint16_t)(data[0] | ((uint16_t)data[1] << 8U));
    reading->infrared = (uint16_t)(data[2] | ((uint16_t)data[3] << 8U));
    return to_millilux(reading);
}
