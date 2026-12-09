#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/sensirion.h"
#include "corely/status.h"
#include "sensirion_hal_internal.h"
#include "sgp40_i2c.h"
#include "sgp41_i2c.h"
#include "sht4x_i2c.h"

#define HUMIDITY_FULL_MPCT 100000
#define TEMPERATURE_LOW_MC (-45000)
#define TEMPERATURE_HIGH_MC 130000
#define TEMPERATURE_SPAN_MC 175000
#define TICKS_FULL 65535
#define NO_MEASUREMENT_LOW 0x0000U
#define NO_MEASUREMENT_HIGH 0xFFFFU

static const corely_climate_t typical = {25000, 50000};

static int32_t crop_humidity(int32_t milli)
{
    if (milli < 0)
    {
        return 0;
    }
    return (milli > HUMIDITY_FULL_MPCT) ? HUMIDITY_FULL_MPCT : milli;
}

static int32_t crop_temperature(int32_t milli)
{
    if (milli < TEMPERATURE_LOW_MC)
    {
        return TEMPERATURE_LOW_MC;
    }
    return (milli > TEMPERATURE_HIGH_MC) ? TEMPERATURE_HIGH_MC : milli;
}

static corely_status_t result(int16_t error)
{
    corely_status_t status = corely_sensirion_last_status();

    if (error == 0)
    {
        return CORELY_OK;
    }
    return (status != CORELY_OK) ? status : CORELY_E_IO;
}

static uint16_t humidity_ticks(const corely_climate_t *climate)
{
    int64_t milli = crop_humidity(climate->humidity_mpct);

    return (uint16_t)((milli * TICKS_FULL) / HUMIDITY_FULL_MPCT);
}

static uint16_t temperature_ticks(const corely_climate_t *climate)
{
    int64_t milli = crop_temperature(climate->temperature_mc) - TEMPERATURE_LOW_MC;

    return (uint16_t)((milli * TICKS_FULL) / TEMPERATURE_SPAN_MC);
}

static bool measured(uint16_t raw)
{
    return (raw != NO_MEASUREMENT_LOW) && (raw != NO_MEASUREMENT_HIGH);
}

corely_status_t corely_sht40_read(corely_climate_t *climate)
{
    int32_t temperature = 0;
    int32_t humidity = 0;

    if (climate == NULL)
    {
        return CORELY_E_INVALID;
    }
    corely_sensirion_clear_status();
    sht4x_init(CORELY_SHT40_ADDRESS);
    corely_status_t status = result(sht4x_measure_high_precision(&temperature, &humidity));
    if (status == CORELY_OK)
    {
        climate->temperature_mc = temperature;
        climate->humidity_mpct = crop_humidity(humidity);
    }
    return status;
}

corely_status_t corely_sht40_serial(uint32_t *serial)
{
    if (serial == NULL)
    {
        return CORELY_E_INVALID;
    }
    corely_sensirion_clear_status();
    sht4x_init(CORELY_SHT40_ADDRESS);
    return result(sht4x_serial_number(serial));
}

corely_status_t corely_sgp41_condition(const corely_climate_t *climate, uint16_t *voc_raw)
{
    const corely_climate_t *used = (climate == NULL) ? &typical : climate;

    if (voc_raw == NULL)
    {
        return CORELY_E_INVALID;
    }
    corely_sensirion_clear_status();
    return result(
        sgp41_execute_conditioning(humidity_ticks(used), temperature_ticks(used), voc_raw));
}

corely_status_t corely_sgp41_measure(const corely_climate_t *climate, corely_gas_raw_t *raw)
{
    const corely_climate_t *used = (climate == NULL) ? &typical : climate;

    if (raw == NULL)
    {
        return CORELY_E_INVALID;
    }
    corely_sensirion_clear_status();
    corely_status_t status = result(sgp41_measure_raw_signals(
        humidity_ticks(used), temperature_ticks(used), &raw->voc, &raw->nox));
    if ((status == CORELY_OK) && (!measured(raw->voc) || !measured(raw->nox)))
    {
        status = CORELY_E_IO;
    }
    return status;
}

corely_status_t corely_sgp41_heater_off(void)
{
    corely_sensirion_clear_status();
    return result(sgp41_turn_heater_off());
}

corely_status_t corely_sgp41_serial(uint16_t serial[CORELY_SGP_SERIAL_WORDS])
{
    if (serial == NULL)
    {
        return CORELY_E_INVALID;
    }
    corely_sensirion_clear_status();
    return result(sgp41_get_serial_number(serial));
}

corely_status_t corely_sgp40_measure(const corely_climate_t *climate, uint16_t *voc_raw)
{
    const corely_climate_t *used = (climate == NULL) ? &typical : climate;

    if (voc_raw == NULL)
    {
        return CORELY_E_INVALID;
    }
    corely_sensirion_clear_status();
    corely_status_t status =
        result(sgp40_measure_raw_signal(humidity_ticks(used), temperature_ticks(used), voc_raw));
    if ((status == CORELY_OK) && !measured(*voc_raw))
    {
        status = CORELY_E_IO;
    }
    return status;
}

corely_status_t corely_sgp40_heater_off(void)
{
    corely_sensirion_clear_status();
    return result(sgp40_turn_heater_off());
}

corely_status_t corely_sgp40_serial(uint16_t serial[CORELY_SGP_SERIAL_WORDS])
{
    if (serial == NULL)
    {
        return CORELY_E_INVALID;
    }
    corely_sensirion_clear_status();
    return result(sgp40_get_serial_number(serial, CORELY_SGP_SERIAL_WORDS));
}
