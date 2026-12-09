#ifndef CORELY_HOST_I2C_H
#define CORELY_HOST_I2C_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

typedef struct
{
    uint8_t address;
    const uint8_t *write;
    size_t write_length;
    const uint8_t *read;
    size_t read_length;
    corely_status_t result;
} corely_host_i2c_step_t;

void corely_host_i2c_script(const corely_host_i2c_step_t *steps, size_t count);

size_t corely_host_i2c_remaining(void);

bool corely_host_i2c_mismatched(void);

void corely_host_i2c_recover_result(corely_status_t result);

uint32_t corely_host_i2c_recoveries(void);

#endif
