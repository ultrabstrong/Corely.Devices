#include "corely/port/i2c.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/status.h"

#define SHT40_ADDRESS 0x44U
#define SHT40_ANSWER_BYTES 6U

static const uint8_t sht40_answer[SHT40_ANSWER_BYTES] = {0x66U, 0x66U, 0x93U, 0x80U, 0x00U, 0xA2U};

corely_status_t corely_i2c_transfer(const corely_i2c_transfer_t *transfer)
{
    if (transfer == NULL)
    {
        return CORELY_E_INVALID;
    }
    if ((transfer->address != SHT40_ADDRESS) || (transfer->read_length > SHT40_ANSWER_BYTES))
    {
        return CORELY_E_IO;
    }
    if (transfer->read_length > 0U)
    {
        memcpy(transfer->read, sht40_answer, transfer->read_length);
    }
    return CORELY_OK;
}

corely_status_t corely_i2c_recover(void)
{
    return CORELY_OK;
}

void corely_i2c_release(void)
{
}
