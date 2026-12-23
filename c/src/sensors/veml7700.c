#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/port/i2c.h"
#include "corely/port/os.h"
#include "corely/status.h"
#include "corely/veml7700.h"

#define TRANSFER_TIMEOUT_MS 20U
#define CONFIGURATION 0x00U
#define POWER_SAVING 0x03U
#define ALS 0x04U
#define IDENTITY 0x07U
#define DEVICE_ID 0x81U
#define SHUT_DOWN 0x0001U
#define GAIN_SHIFT 11U
#define TIME_SHIFT 6U
#define START_UP_MS 3U
#define MARGIN_DIVISOR 4U
#define GAIN_LOWEST 1U
#define GAIN_HIGHEST 4U
#define TIME_START 0
#define TIME_SHORTEST (-2)
#define TIME_LONGEST 1
#define COUNTS_TOO_LOW 100U
#define COUNTS_TOO_HIGH 10000U
#define COUNTS_FULL 0xFFFFU
#define FINEST_MICROLUX 4200U
#define SHORTEST_MS 25U
#define LONGEST_MS 800U
#define GAIN_CORRECTED 2U
#define MICRO_PER_MILLI 1000U
#define MILLI_PER_LUX 1000.0F
#define LUX_MAX ((float)CORELY_VEML7700_MILLILUX_MAX / MILLI_PER_LUX)
#define HALF 0.5F
#define CORRECTION_A 6.0135e-13F
#define CORRECTION_B (-9.3924e-9F)
#define CORRECTION_C 8.1488e-5F
#define CORRECTION_D 1.0023F

static const uint16_t gain_codes[GAIN_HIGHEST + 1U] = {0U, 2U, 3U, 0U, 1U};
static const uint32_t gain_steps_finer[GAIN_HIGHEST + 1U] = {0U, 16U, 8U, 2U, 1U};
static const uint16_t time_codes[] = {12U, 8U, 0U, 1U, 2U, 3U};

static corely_status_t write_word(uint8_t command, uint16_t value)
{
    uint8_t bytes[3] = {command, (uint8_t)(value & 0xFFU), (uint8_t)(value >> 8U)};
    corely_i2c_transfer_t transfer = {CORELY_VEML7700_ADDRESS, bytes, sizeof(bytes), NULL, 0U,
                                      TRANSFER_TIMEOUT_MS};

    return corely_i2c_transfer(&transfer);
}

static corely_status_t read_word(uint8_t command, uint16_t *value)
{
    uint8_t bytes[2] = {0U, 0U};
    corely_i2c_transfer_t transfer = {CORELY_VEML7700_ADDRESS, &command,           1U, bytes,
                                      sizeof(bytes),           TRANSFER_TIMEOUT_MS};
    corely_status_t status = corely_i2c_transfer(&transfer);

    if (status == CORELY_OK)
    {
        *value = (uint16_t)(bytes[0] | ((uint16_t)bytes[1] << 8U));
    }
    return status;
}

static uint32_t time_ms(int8_t time_step)
{
    return (time_step >= 0) ? (100U << (uint32_t)time_step) : (100U >> (uint32_t)(-time_step));
}

static uint16_t configuration(const corely_light_reading_t *reading)
{
    uint16_t gain = (uint16_t)(gain_codes[reading->gain_step] << GAIN_SHIFT);
    uint16_t time = (uint16_t)(time_codes[reading->time_step - TIME_SHORTEST] << TIME_SHIFT);

    return (uint16_t)(gain | time);
}

static corely_status_t measure(corely_light_reading_t *reading)
{
    uint16_t settings = configuration(reading);
    corely_status_t status = write_word(CONFIGURATION, (uint16_t)(settings | SHUT_DOWN));

    if (status == CORELY_OK)
    {
        status = write_word(CONFIGURATION, settings);
    }
    if (status == CORELY_OK)
    {
        uint32_t integration_ms = time_ms(reading->time_step);
        corely_os_delay_ms(START_UP_MS + integration_ms + (integration_ms / MARGIN_DIVISOR));
        status = read_word(ALS, &reading->counts);
    }
    return status;
}

corely_status_t corely_veml7700_open(void)
{
    uint16_t identity = 0U;
    corely_status_t status = read_word(IDENTITY, &identity);

    if (status != CORELY_OK)
    {
        return status;
    }
    if ((identity & 0xFFU) != DEVICE_ID)
    {
        return CORELY_E_NOT_FOUND;
    }
    status = write_word(CONFIGURATION, SHUT_DOWN);
    if (status == CORELY_OK)
    {
        status = write_word(POWER_SAVING, 0U);
    }
    return status;
}

static float corrected(float lux)
{
    return lux *
           (CORRECTION_D + (lux * (CORRECTION_C + (lux * (CORRECTION_B + (lux * CORRECTION_A))))));
}

static void to_millilux(corely_light_reading_t *reading)
{
    uint32_t microlux_per_count = FINEST_MICROLUX * gain_steps_finer[reading->gain_step] *
                                  (LONGEST_MS / time_ms(reading->time_step));
    uint64_t microlux = (uint64_t)reading->counts * microlux_per_count;
    float lux = (float)microlux / (float)(MICRO_PER_MILLI * MICRO_PER_MILLI);

    if (reading->gain_step <= GAIN_CORRECTED)
    {
        lux = corrected(lux);
    }
    reading->saturated = (lux > LUX_MAX) || (reading->counts == COUNTS_FULL);
    reading->millilux = reading->saturated ? CORELY_VEML7700_MILLILUX_MAX
                                           : (uint32_t)((lux * MILLI_PER_LUX) + HALF);
}

static corely_status_t range_up(corely_light_reading_t *reading)
{
    corely_status_t status = CORELY_OK;

    while ((status == CORELY_OK) && (reading->counts <= COUNTS_TOO_LOW) &&
           ((reading->gain_step < GAIN_HIGHEST) || (reading->time_step < TIME_LONGEST)))
    {
        if (reading->gain_step < GAIN_HIGHEST)
        {
            reading->gain_step++;
        }
        else
        {
            reading->time_step++;
        }
        status = measure(reading);
    }
    return status;
}

static corely_status_t range_down(corely_light_reading_t *reading)
{
    corely_status_t status = CORELY_OK;

    while ((status == CORELY_OK) && (reading->counts > COUNTS_TOO_HIGH) &&
           (reading->time_step > TIME_SHORTEST))
    {
        reading->time_step--;
        status = measure(reading);
    }
    return status;
}

static void start_from_lowest(corely_light_reading_t *reading)
{
    reading->gain_step = GAIN_LOWEST;
    reading->time_step = TIME_START;
}

static bool is_worth_starting_from(const corely_light_reading_t *reading)
{
    return (reading->gain_step >= GAIN_LOWEST) && (reading->gain_step <= GAIN_HIGHEST) &&
           (reading->time_step >= TIME_START) && (reading->time_step <= TIME_LONGEST);
}

static bool is_past(const corely_light_reading_t *reading)
{
    return (reading->counts > COUNTS_TOO_HIGH) && (reading->gain_step > GAIN_LOWEST);
}

corely_status_t corely_veml7700_read(corely_light_reading_t *reading)
{
    if (reading == NULL)
    {
        return CORELY_E_INVALID;
    }
    if (!is_worth_starting_from(reading))
    {
        start_from_lowest(reading);
    }
    reading->millilux = 0U;
    reading->saturated = false;
    corely_status_t status = measure(reading);
    if ((status == CORELY_OK) && is_past(reading))
    {
        start_from_lowest(reading);
        status = measure(reading);
    }
    if (status == CORELY_OK)
    {
        status = range_up(reading);
    }
    if (status == CORELY_OK)
    {
        status = range_down(reading);
    }
    corely_status_t stopped = write_word(CONFIGURATION, SHUT_DOWN);
    if (status == CORELY_OK)
    {
        status = stopped;
    }
    if (status == CORELY_OK)
    {
        to_millilux(reading);
    }
    else
    {
        reading->gain_step = 0U;
    }
    return status;
}
