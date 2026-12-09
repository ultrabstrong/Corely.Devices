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

void corely_host_i2c_script(const corely_host_i2c_step_t *steps, size_t count)
{
    script = steps;
    script_count = (steps == NULL) ? 0U : count;
    used = 0U;
    mismatched = false;
    recover_result = CORELY_OK;
    recoveries = 0U;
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
