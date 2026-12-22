#ifndef CORELY_VEML7700_H
#define CORELY_VEML7700_H

#include <stdbool.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_VEML7700_ADDRESS 0x10U
#define CORELY_VEML7700_MILLILUX_MAX 120000000U

typedef struct
{
    uint32_t millilux;
    uint16_t counts;
    uint8_t gain_step;
    int8_t time_step;
    bool saturated;
} corely_light_reading_t;

CORELY_MUST_CHECK corely_status_t corely_veml7700_open(void);

CORELY_MUST_CHECK corely_status_t corely_veml7700_read(corely_light_reading_t *reading);

#endif
