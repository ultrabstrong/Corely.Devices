#ifndef CORELY_HOST_BLE_H
#define CORELY_HOST_BLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_HOST_BLE_SENT_MAX 4096U

void corely_host_ble_reset(void);

CORELY_MUST_CHECK corely_status_t corely_host_ble_connect(size_t mtu);

CORELY_MUST_CHECK corely_status_t corely_host_ble_write(const uint8_t *data, size_t length);

CORELY_MUST_CHECK corely_status_t corely_host_ble_confirm(bool arrived);

void corely_host_ble_leave(void);

bool corely_host_ble_advertising(uint8_t *state);

size_t corely_host_ble_sent(const uint8_t **sent);

#endif
