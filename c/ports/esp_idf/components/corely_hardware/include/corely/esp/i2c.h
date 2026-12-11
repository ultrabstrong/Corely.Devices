#ifndef CORELY_ESP_I2C_H
#define CORELY_ESP_I2C_H

#include <stdint.h>

#include "corely/status.h"

typedef struct
{
    uint8_t sda;
    uint8_t scl;
    uint32_t hertz;
} corely_esp_i2c_t;

CORELY_MUST_CHECK corely_status_t corely_esp_i2c_start(const corely_esp_i2c_t *config);

#endif
