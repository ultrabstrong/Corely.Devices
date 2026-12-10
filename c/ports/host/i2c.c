#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/host/i2c.h"
#include "corely/port/i2c.h"
#include "corely/status.h"

static const corely_host_i2c_step_t *script;
static size_t script_count;
static size_t used;
static bool mismatched;
static corely_status_t recover_result;
static uint32_t recoveries;
static bool released;

typedef struct
{
    uint8_t address;
    uint8_t *registers;
    corely_host_i2c_writes_t writes;
    uint8_t pointer;
} host_chip_t;

static host_chip_t chips[CORELY_HOST_I2C_CHIPS];
static size_t chip_count;
static corely_host_i2c_write_t write_log[CORELY_HOST_I2C_LOG];
static size_t logged;

void corely_host_i2c_script(const corely_host_i2c_step_t *steps, size_t count)
{
    script = steps;
    script_count = (steps == NULL) ? 0U : count;
    used = 0U;
    mismatched = false;
    recover_result = CORELY_OK;
    recoveries = 0U;
    released = false;
    chip_count = 0U;
    logged = 0U;
}

void corely_host_i2c_chip(uint8_t address, uint8_t registers[CORELY_HOST_I2C_REGISTERS],
                          corely_host_i2c_writes_t writes)
{
    if ((registers != NULL) && (chip_count < CORELY_HOST_I2C_CHIPS))
    {
        host_chip_t made = {address, registers, writes, 0U};
        chips[chip_count] = made;
        chip_count++;
    }
}

size_t corely_host_i2c_logged(const corely_host_i2c_write_t **writes)
{
    if (writes != NULL)
    {
        *writes = write_log;
    }
    return logged;
}

static host_chip_t *find_chip(uint8_t address)
{
    for (size_t i = 0U; i < chip_count; i++)
    {
        if (chips[i].address == address)
        {
            return &chips[i];
        }
    }
    return NULL;
}

static void store(host_chip_t *chip, uint8_t reg, uint8_t value)
{
    chip->registers[reg] = value;
    if (logged < CORELY_HOST_I2C_LOG)
    {
        corely_host_i2c_write_t entry = {chip->address, reg, value};
        write_log[logged] = entry;
        logged++;
    }
}

static void chip_write(host_chip_t *chip, const uint8_t *data, size_t length)
{
    chip->pointer = data[0];
    if (chip->writes == CORELY_HOST_I2C_ADDRESS_PAIRS)
    {
        for (size_t i = 0U; (i + 1U) < length; i += 2U)
        {
            store(chip, data[i], data[i + 1U]);
        }
        return;
    }
    for (size_t i = 1U; i < length; i++)
    {
        store(chip, chip->pointer, data[i]);
        chip->pointer++;
    }
}

static corely_status_t chip_transfer(const corely_i2c_transfer_t *transfer)
{
    host_chip_t *chip = find_chip(transfer->address);

    if (chip == NULL)
    {
        return CORELY_E_IO;
    }
    if (transfer->write_length > 0U)
    {
        chip_write(chip, transfer->write, transfer->write_length);
    }
    for (size_t i = 0U; i < transfer->read_length; i++)
    {
        transfer->read[i] = chip->registers[chip->pointer];
        chip->pointer++;
    }
    return CORELY_OK;
}

size_t corely_host_i2c_remaining(void)
{
    return script_count - used;
}

bool corely_host_i2c_mismatched(void)
{
    return mismatched;
}

void corely_host_i2c_recover_result(corely_status_t result)
{
    recover_result = result;
}

uint32_t corely_host_i2c_recoveries(void)
{
    return recoveries;
}

static bool matches(const corely_host_i2c_step_t *step, const corely_i2c_transfer_t *transfer)
{
    if ((step->address != transfer->address) || (step->write_length != transfer->write_length) ||
        (step->read_length != transfer->read_length))
    {
        return false;
    }
    return (step->write_length == 0U) ||
           (memcmp(step->write, transfer->write, step->write_length) == 0);
}

corely_status_t corely_i2c_transfer(const corely_i2c_transfer_t *transfer)
{
    if ((transfer == NULL) || ((transfer->write == NULL) && (transfer->write_length > 0U)) ||
        ((transfer->read == NULL) && (transfer->read_length > 0U)) ||
        ((transfer->write_length == 0U) && (transfer->read_length == 0U)))
    {
        return CORELY_E_INVALID;
    }
    released = false;
    if ((used == script_count) && (script_count == 0U))
    {
        return chip_transfer(transfer);
    }
    if ((used == script_count) || !matches(&script[used], transfer))
    {
        mismatched = true;
        return CORELY_E_IO;
    }
    const corely_host_i2c_step_t *step = &script[used];
    used++;
    if ((step->result == CORELY_OK) && (step->read_length > 0U))
    {
        memcpy(transfer->read, step->read, step->read_length);
    }
    return step->result;
}

corely_status_t corely_i2c_recover(void)
{
    recoveries++;
    return recover_result;
}

void corely_i2c_release(void)
{
    released = true;
}

bool corely_host_i2c_released(void)
{
    return released;
}
