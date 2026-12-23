#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "bme280.h"
#include "bme280_defs.h"
#include "bmp5.h"
#include "bmp5_defs.h"
#include "corely/bosch.h"
#include "corely/port/i2c.h"
#include "corely/port/os.h"
#include "corely/status.h"

#define TRANSFER_TIMEOUT_MS 20U
#define WRITE_MAX 32U
#define MICROSECONDS_PER_MILLISECOND 1000U
#define INTERFACE_FAILED (-1)
#define MILLI 1000.0F
#define HALF 0.5F
#define BMP5_READY_TRIES 20U
#define BME280_CENTI_TO_MILLI 10
#define BME280_HUMIDITY_SCALE 1024
#define BME280_TEMPERATURE_LOW (-4000)
#define BME280_TEMPERATURE_HIGH 8500
#define BME280_PRESSURE_LOW 30000U
#define BME280_PRESSURE_HIGH 110000U
#define BME280_HUMIDITY_HIGH 102400U

static int8_t bus_read(uint8_t reg, uint8_t *data, uint32_t length, void *context)
{
    corely_bosch_bus_t *bus = (corely_bosch_bus_t *)context;
    corely_i2c_transfer_t transfer = {bus->address, &reg, 1U, data, length, TRANSFER_TIMEOUT_MS};

    bus->last = corely_i2c_transfer(&transfer);
    return (bus->last == CORELY_OK) ? 0 : INTERFACE_FAILED;
}

static int8_t bus_write(uint8_t reg, const uint8_t *data, uint32_t length, void *context)
{
    corely_bosch_bus_t *bus = (corely_bosch_bus_t *)context;
    uint8_t buffer[WRITE_MAX + 1U];

    if (length > WRITE_MAX)
    {
        bus->last = CORELY_E_TOO_LARGE;
        return INTERFACE_FAILED;
    }
    buffer[0] = reg;
    memcpy(&buffer[1], data, length);
    corely_i2c_transfer_t transfer = {bus->address, buffer, length + 1U,
                                      NULL,         0U,     TRANSFER_TIMEOUT_MS};
    bus->last = corely_i2c_transfer(&transfer);
    return (bus->last == CORELY_OK) ? 0 : INTERFACE_FAILED;
}

static void bus_delay(uint32_t period, void *context)
{
    uint32_t whole = period / MICROSECONDS_PER_MILLISECOND;
    uint32_t part = ((period % MICROSECONDS_PER_MILLISECOND) > 0U) ? 1U : 0U;

    (void)context;
    corely_os_delay_ms(whole + part);
}

static int32_t rounded(float value)
{
    return (int32_t)(value + ((value >= 0.0F) ? HALF : -HALF));
}

static corely_status_t bmp5_status(const corely_bmp580_t *chip, int8_t result)
{
    switch (result)
    {
        case BMP5_OK:
            return CORELY_OK;
        case BMP5_E_COM_FAIL:
            return (chip->bus.last != CORELY_OK) ? chip->bus.last : CORELY_E_IO;
        case BMP5_E_DEV_NOT_FOUND:
        case BMP5_E_INVALID_CHIP_ID:
            return CORELY_E_NOT_FOUND;
        default:
            return CORELY_E_IO;
    }
}

static int8_t bmp5_configure(corely_bmp580_t *chip)
{
    struct bmp5_iir_config iir;
    struct bmp5_int_source_select sources;
    int8_t result = bmp5_set_power_mode(BMP5_POWERMODE_STANDBY, &chip->dev);

    if (result == BMP5_OK)
    {
        result = bmp5_get_osr_odr_press_config(&chip->config, &chip->dev);
    }
    if (result == BMP5_OK)
    {
        chip->config.press_en = BMP5_ENABLE;
        result = bmp5_set_osr_odr_press_config(&chip->config, &chip->dev);
    }
    if (result == BMP5_OK)
    {
        memset(&iir, 0, sizeof(iir));
        iir.set_iir_t = BMP5_IIR_FILTER_COEFF_1;
        iir.set_iir_p = BMP5_IIR_FILTER_COEFF_1;
        iir.shdw_set_iir_t = BMP5_ENABLE;
        iir.shdw_set_iir_p = BMP5_ENABLE;
        iir.iir_flush_forced_en = BMP5_ENABLE;
        result = bmp5_set_iir_config(&iir, &chip->dev);
    }
    if (result == BMP5_OK)
    {
        memset(&sources, 0, sizeof(sources));
        sources.drdy_en = BMP5_ENABLE;
        result = bmp5_int_source_select(&sources, &chip->dev);
    }
    return result;
}

corely_status_t corely_bmp580_open(corely_bmp580_t *chip, uint8_t address)
{
    if (chip == NULL)
    {
        return CORELY_E_INVALID;
    }
    memset(chip, 0, sizeof(*chip));
    chip->bus.address = address;
    chip->bus.last = CORELY_OK;
    chip->dev.intf_ptr = &chip->bus;
    chip->dev.read = bus_read;
    chip->dev.write = bus_write;
    chip->dev.delay_us = bus_delay;
    chip->dev.intf = BMP5_I2C_INTF;
    int8_t result = bmp5_soft_reset(&chip->dev);
    if (result == BMP5_OK)
    {
        result = bmp5_init(&chip->dev);
    }
    if (result == BMP5_OK)
    {
        result = bmp5_configure(chip);
    }
    return bmp5_status(chip, result);
}

static int8_t bmp5_wait_ready(corely_bmp580_t *chip)
{
    uint8_t status = 0U;

    for (uint32_t i = 0U; i < BMP5_READY_TRIES; i++)
    {
        int8_t result = bmp5_get_interrupt_status(&status, &chip->dev);
        if ((result != BMP5_OK) || ((status & BMP5_INT_ASSERTED_DRDY) != 0U))
        {
            return result;
        }
        corely_os_delay_ms(1U);
    }
    return BMP5_E_COM_FAIL;
}

corely_status_t corely_bmp580_read(corely_bmp580_t *chip, corely_pressure_t *reading)
{
    struct bmp5_sensor_data data;

    if ((chip == NULL) || (reading == NULL))
    {
        return CORELY_E_INVALID;
    }
    chip->bus.last = CORELY_OK;
    int8_t result = bmp5_set_power_mode(BMP5_POWERMODE_FORCED, &chip->dev);
    if (result == BMP5_OK)
    {
        result = bmp5_wait_ready(chip);
        if ((result == BMP5_E_COM_FAIL) && (chip->bus.last == CORELY_OK))
        {
            return CORELY_E_TIMEOUT;
        }
    }
    if (result == BMP5_OK)
    {
        result = bmp5_get_sensor_data(&data, &chip->config, &chip->dev);
    }
    if (result == BMP5_OK)
    {
        reading->temperature_mc = rounded(data.temperature * MILLI);
        reading->pressure_pa = (uint32_t)rounded(data.pressure);
    }
    return bmp5_status(chip, result);
}

static corely_status_t bme280_status(const corely_bme280_t *chip, int8_t result)
{
    switch (result)
    {
        case BME280_OK:
            return CORELY_OK;
        case BME280_E_COMM_FAIL:
            return (chip->bus.last != CORELY_OK) ? chip->bus.last : CORELY_E_IO;
        case BME280_E_DEV_NOT_FOUND:
            return CORELY_E_NOT_FOUND;
        default:
            return CORELY_E_IO;
    }
}

corely_status_t corely_bme280_open(corely_bme280_t *chip, uint8_t address)
{
    if (chip == NULL)
    {
        return CORELY_E_INVALID;
    }
    memset(chip, 0, sizeof(*chip));
    chip->bus.address = address;
    chip->bus.last = CORELY_OK;
    chip->dev.intf_ptr = &chip->bus;
    chip->dev.read = bus_read;
    chip->dev.write = bus_write;
    chip->dev.delay_us = bus_delay;
    chip->dev.intf = BME280_I2C_INTF;
    chip->settings.osr_p = BME280_OVERSAMPLING_1X;
    chip->settings.osr_t = BME280_OVERSAMPLING_1X;
    chip->settings.osr_h = BME280_OVERSAMPLING_1X;
    chip->settings.filter = BME280_FILTER_COEFF_OFF;
    int8_t result = bme280_init(&chip->dev);
    if (result == BME280_OK)
    {
        result = bme280_set_sensor_settings(BME280_SEL_ALL_SETTINGS, &chip->settings, &chip->dev);
    }
    return bme280_status(chip, result);
}

static bool on_a_clamp(const struct bme280_data *data)
{
    return (data->temperature <= BME280_TEMPERATURE_LOW) ||
           (data->temperature >= BME280_TEMPERATURE_HIGH) ||
           (data->pressure <= BME280_PRESSURE_LOW) || (data->pressure >= BME280_PRESSURE_HIGH) ||
           (data->humidity == 0U) || (data->humidity >= BME280_HUMIDITY_HIGH);
}

corely_status_t corely_bme280_read(corely_bme280_t *chip, corely_weather_t *reading)
{
    struct bme280_data data;
    uint32_t wait_us = 0U;

    if ((chip == NULL) || (reading == NULL))
    {
        return CORELY_E_INVALID;
    }
    chip->bus.last = CORELY_OK;
    int8_t result =
        bme280_set_sensor_settings(BME280_SEL_ALL_SETTINGS, &chip->settings, &chip->dev);
    if (result == BME280_OK)
    {
        result = bme280_set_sensor_mode(BME280_POWERMODE_FORCED, &chip->dev);
    }
    if (result == BME280_OK)
    {
        result = bme280_cal_meas_delay(&wait_us, &chip->settings);
    }
    if (result == BME280_OK)
    {
        bus_delay(wait_us, NULL);
        result = bme280_get_sensor_data(BME280_ALL, &data, &chip->dev);
    }
    if (result != BME280_OK)
    {
        return bme280_status(chip, result);
    }
    if (on_a_clamp(&data))
    {
        return CORELY_E_IO;
    }
    reading->temperature_mc = data.temperature * BME280_CENTI_TO_MILLI;
    reading->humidity_mpct = (int32_t)(((int64_t)data.humidity * 1000) / BME280_HUMIDITY_SCALE);
    reading->pressure_pa = data.pressure;
    return CORELY_OK;
}
