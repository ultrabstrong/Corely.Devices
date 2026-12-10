#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/host/device.h"
#include "corely/port/device.h"
#include "corely/status.h"

#define FACTORY_MAX 64U

static uint8_t own_mac[CORELY_DEVICE_MAC_BYTES];
static uint8_t own_seed[CORELY_DEVICE_SEED_BYTES];
static uint8_t own_factory[FACTORY_MAX];
static size_t factory_length;
static bool has_seed;
static uint32_t heap_low;

void corely_host_device_reset(void)
{
    memset(own_mac, 0, sizeof(own_mac));
    memset(own_seed, 0, sizeof(own_seed));
    factory_length = 0U;
    has_seed = false;
    heap_low = 0U;
}

void corely_host_device_set_mac(const uint8_t mac[CORELY_DEVICE_MAC_BYTES])
{
    memcpy(own_mac, mac, sizeof(own_mac));
}

void corely_host_device_set_seed(const uint8_t seed[CORELY_DEVICE_SEED_BYTES])
{
    memcpy(own_seed, seed, sizeof(own_seed));
    has_seed = true;
}

void corely_host_device_set_factory(const uint8_t *data, size_t length)
{
    factory_length = (length < sizeof(own_factory)) ? length : sizeof(own_factory);
    memcpy(own_factory, data, factory_length);
}

corely_status_t corely_device_mac(uint8_t out[CORELY_DEVICE_MAC_BYTES])
{
    memcpy(out, own_mac, sizeof(own_mac));
    return CORELY_OK;
}

corely_status_t corely_device_seed(uint8_t out[CORELY_DEVICE_SEED_BYTES])
{
    if (!has_seed)
    {
        return CORELY_E_NOT_FOUND;
    }
    memcpy(out, own_seed, sizeof(own_seed));
    return CORELY_OK;
}

corely_status_t corely_device_factory(uint8_t *out, size_t length)
{
    if (factory_length == 0U)
    {
        return CORELY_E_NOT_FOUND;
    }
    if (length > factory_length)
    {
        return CORELY_E_TOO_LARGE;
    }
    memcpy(out, own_factory, length);
    return CORELY_OK;
}

const char *corely_device_chip(void)
{
    return "host";
}

void corely_host_device_set_heap_low(uint32_t bytes)
{
    heap_low = bytes;
}

uint32_t corely_device_heap_low(void)
{
    return heap_low;
}
