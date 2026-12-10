#include "corely/port/device.h"

#include <malloc.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/pico/radio.h"
#include "corely/port/rand.h"
#include "corely/status.h"
#include "files.h"
#include "pico/cyw43_arch.h"

#define SEED_FILE "/seed"

extern char end;
extern char __HeapLimit;

corely_status_t corely_device_mac(uint8_t out[CORELY_DEVICE_MAC_BYTES])
{
    _Static_assert(sizeof(cyw43_state.mac) == CORELY_DEVICE_MAC_BYTES, "a MAC is six bytes");

    if (out == NULL)
    {
        return CORELY_E_INVALID;
    }
    if (!corely_pico_radio_ready())
    {
        return CORELY_E_STATE;
    }
    memcpy(out, cyw43_state.mac, CORELY_DEVICE_MAC_BYTES);
    return CORELY_OK;
}

corely_status_t corely_device_seed(uint8_t out[CORELY_DEVICE_SEED_BYTES])
{
    size_t length = 0U;

    if (out == NULL)
    {
        return CORELY_E_INVALID;
    }
    corely_status_t status = pico_file_read(SEED_FILE, out, CORELY_DEVICE_SEED_BYTES, &length);
    if ((status == CORELY_OK) && (length != CORELY_DEVICE_SEED_BYTES))
    {
        return CORELY_E_IO;
    }
    if (status != CORELY_E_NOT_FOUND)
    {
        return status;
    }
    status = corely_rand_fill(out, CORELY_DEVICE_SEED_BYTES);
    return (status == CORELY_OK) ? pico_file_write(SEED_FILE, out, CORELY_DEVICE_SEED_BYTES)
                                 : status;
}

corely_status_t corely_device_factory(uint8_t *out, size_t length)
{
    (void)length;
    return (out == NULL) ? CORELY_E_INVALID : CORELY_E_NOT_FOUND;
}

const char *corely_device_chip(void)
{
    return "rp2350";
}

uint32_t corely_device_heap_low(void)
{
    size_t whole = (size_t)(&__HeapLimit - &end);
    size_t taken = mallinfo().arena;

    return (taken < whole) ? (uint32_t)(whole - taken) : 0U;
}
