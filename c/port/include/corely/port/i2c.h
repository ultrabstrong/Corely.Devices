#ifndef CORELY_PORT_I2C_H
#define CORELY_PORT_I2C_H

#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

typedef struct
{
    uint8_t address;
    const uint8_t *write;
    size_t write_length;
    uint8_t *read;
    size_t read_length;
    uint32_t timeout_ms;
} corely_i2c_transfer_t;

CORELY_MUST_CHECK corely_status_t corely_i2c_transfer(const corely_i2c_transfer_t *transfer);

CORELY_MUST_CHECK corely_status_t corely_i2c_recover(void);

void corely_i2c_release(void);

#endif
