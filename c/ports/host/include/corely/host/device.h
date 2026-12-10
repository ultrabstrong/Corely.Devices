#ifndef CORELY_HOST_DEVICE_H
#define CORELY_HOST_DEVICE_H

#include <stddef.h>
#include <stdint.h>

#include "corely/port/device.h"

void corely_host_device_reset(void);

void corely_host_device_set_heap_low(uint32_t bytes);

void corely_host_device_set_mac(const uint8_t mac[CORELY_DEVICE_MAC_BYTES]);

void corely_host_device_set_seed(const uint8_t seed[CORELY_DEVICE_SEED_BYTES]);

void corely_host_device_set_factory(const uint8_t *data, size_t length);

#endif
