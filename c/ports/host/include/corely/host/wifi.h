#ifndef CORELY_HOST_WIFI_H
#define CORELY_HOST_WIFI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/port/wifi.h"
#include "corely/status.h"

void corely_host_wifi_reset(void);

CORELY_MUST_CHECK corely_status_t corely_host_wifi_scanned(const corely_wifi_network_t *networks,
                                                           size_t count);

CORELY_MUST_CHECK corely_status_t corely_host_wifi_joined(bool joined, int8_t rssi);

void corely_host_wifi_lose(void);

bool corely_host_wifi_joining(char ssid[CORELY_WIFI_SSID_MAX + 1U],
                              char password[CORELY_WIFI_PASSWORD_MAX + 1U]);

#endif
