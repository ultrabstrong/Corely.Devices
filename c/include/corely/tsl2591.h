#ifndef CORELY_TSL2591_H
#define CORELY_TSL2591_H

#include <stdbool.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_TSL2591_ADDRESS 0x29U
#define CORELY_TSL2591_MILLILUX_MAX 88000000U

typedef struct
{
    uint32_t millilux;
    uint16_t full;
    uint16_t infrared;
    bool low_gain;
    bool saturated;
} corely_tsl2591_reading_t;

CORELY_MUST_CHECK corely_status_t corely_tsl2591_open(void);

CORELY_MUST_CHECK corely_status_t corely_tsl2591_read(corely_tsl2591_reading_t *reading);

#endif
