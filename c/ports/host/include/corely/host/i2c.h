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

#define CORELY_HOST_I2C_CHIPS 4U
#define CORELY_HOST_I2C_REGISTERS 256U
#define CORELY_HOST_I2C_LOG 128U

typedef enum
{
    CORELY_HOST_I2C_AUTO_INCREMENT = 1,
    CORELY_HOST_I2C_ADDRESS_PAIRS
} corely_host_i2c_writes_t;

typedef struct
{
    uint8_t address;
    uint8_t reg;
    uint8_t value;
} corely_host_i2c_write_t;

void corely_host_i2c_chip(uint8_t address, uint8_t registers[CORELY_HOST_I2C_REGISTERS],
                          corely_host_i2c_writes_t writes);

size_t corely_host_i2c_logged(const corely_host_i2c_write_t **writes);

void corely_host_i2c_script(const corely_host_i2c_step_t *steps, size_t count);

size_t corely_host_i2c_remaining(void);

bool corely_host_i2c_mismatched(void);

void corely_host_i2c_recover_result(corely_status_t result);

uint32_t corely_host_i2c_recoveries(void);

bool corely_host_i2c_released(void);

#endif
