#ifndef CORELY_PORT_DEVICE_H
#define CORELY_PORT_DEVICE_H

#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_DEVICE_MAC_BYTES 6U
#define CORELY_DEVICE_SEED_BYTES 32U

CORELY_MUST_CHECK corely_status_t corely_device_mac(uint8_t out[CORELY_DEVICE_MAC_BYTES]);

CORELY_MUST_CHECK corely_status_t corely_device_seed(uint8_t out[CORELY_DEVICE_SEED_BYTES]);

CORELY_MUST_CHECK corely_status_t corely_device_factory(uint8_t *out, size_t length);

const char *corely_device_chip(void);

uint32_t corely_device_heap_low(void);

#endif
