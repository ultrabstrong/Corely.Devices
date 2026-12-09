#ifndef CORELY_BOSCH_H
#define CORELY_BOSCH_H

#include <stdint.h>

#include "bme280.h"
#include "bme280_defs.h"
#include "bmp5.h"
#include "bmp5_defs.h"
#include "corely/status.h"

#define CORELY_BMP580_ADDRESS 0x47U
#define CORELY_BME280_ADDRESS 0x76U

typedef struct
{
    int32_t temperature_mc;
    uint32_t pressure_pa;
} corely_pressure_t;

typedef struct
{
    int32_t temperature_mc;
    int32_t humidity_mpct;
    uint32_t pressure_pa;
} corely_weather_t;

typedef struct
{
    uint8_t address;
    corely_status_t last;
} corely_bosch_bus_t;

typedef struct
{
    corely_bosch_bus_t bus;
    struct bmp5_dev dev;
    struct bmp5_osr_odr_press_config config;
} corely_bmp580_t;

typedef struct
{
    corely_bosch_bus_t bus;
    struct bme280_dev dev;
    struct bme280_settings settings;
} corely_bme280_t;

CORELY_MUST_CHECK corely_status_t corely_bmp580_open(corely_bmp580_t *chip, uint8_t address);

CORELY_MUST_CHECK corely_status_t corely_bmp580_read(corely_bmp580_t *chip,
                                                     corely_pressure_t *reading);

CORELY_MUST_CHECK corely_status_t corely_bme280_open(corely_bme280_t *chip, uint8_t address);

CORELY_MUST_CHECK corely_status_t corely_bme280_read(corely_bme280_t *chip,
                                                     corely_weather_t *reading);

#endif
