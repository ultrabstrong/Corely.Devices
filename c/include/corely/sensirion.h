#ifndef CORELY_SENSIRION_H
#define CORELY_SENSIRION_H

#include <stdint.h>

#include "corely/status.h"

#define CORELY_SHT40_ADDRESS 0x44U
#define CORELY_SGP_ADDRESS 0x59U
#define CORELY_SGP_SERIAL_WORDS 3U

typedef struct
{
    int32_t temperature_mc;
    int32_t humidity_mpct;
} corely_climate_t;

typedef struct
{
    uint16_t voc;
    uint16_t nox;
} corely_gas_raw_t;

CORELY_MUST_CHECK corely_status_t corely_sht40_read(corely_climate_t *climate);

CORELY_MUST_CHECK corely_status_t corely_sht40_serial(uint32_t *serial);

CORELY_MUST_CHECK corely_status_t corely_sgp41_condition(const corely_climate_t *climate,
                                                         uint16_t *voc_raw);

CORELY_MUST_CHECK corely_status_t corely_sgp41_measure(const corely_climate_t *climate,
                                                       corely_gas_raw_t *raw);

CORELY_MUST_CHECK corely_status_t corely_sgp41_heater_off(void);

CORELY_MUST_CHECK corely_status_t corely_sgp41_serial(uint16_t serial[CORELY_SGP_SERIAL_WORDS]);

CORELY_MUST_CHECK corely_status_t corely_sgp40_measure(const corely_climate_t *climate,
                                                       uint16_t *voc_raw);

CORELY_MUST_CHECK corely_status_t corely_sgp40_heater_off(void);

CORELY_MUST_CHECK corely_status_t corely_sgp40_serial(uint16_t serial[CORELY_SGP_SERIAL_WORDS]);

#endif
